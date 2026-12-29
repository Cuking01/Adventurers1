#include "generator.hpp"
#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {
namespace {
std::string_view unqualified(const Function& fn) {
    if (fn.special == Special::destructor) return "~";
    auto name = std::string_view(fn.name.text);
    return name.substr(memberSeparator(name) + 2);
}

bool overrides(const Function& candidate, const Function& slot) {
    if (!candidate.method() || candidate.special == Special::constructor ||
        candidate.refQualifier != slot.refQualifier || unqualified(candidate) != unqualified(slot))
        return false;
    auto& a = candidate.type->parameters;
    auto& b = slot.type->parameters;
    return a[0]->sub->readOnly == b[0]->sub->readOnly &&
           std::equal(a.begin() + 1, a.end(), b.begin() + 1, b.end());
}

// Validate every overridden declaration while building the class, even
// for abstract classes that will never be instantiated. A result conversion
// has a path of its own, independent of the adjustment to the receiver.
Base covariantResult(Unit& unit, const Function& fn, const Function& slot) {
    auto from = fn.type->sub, to = slot.type->sub;
    if ((!from->pointer() && !from->reference()) || from->tag != to->tag || from->readOnly != to->readOnly ||
        from->sub->tag != Tag::Record || to->sub->tag != Tag::Record ||
        (from->sub->readOnly && !to->sub->readOnly))
        fail(fn.name, "incompatible override return type");
    auto path = unit.base(from->sub, to->sub);
    if (!path) fail(fn.name, "incompatible override return type");
    if (path->offset == none) fail(fn.name, "ambiguous base in covariant return type");
    if (!unit.accessibleBase(from->sub, *path, &fn))
        fail(fn.name, "inaccessible base in covariant return type");
    return *path;
}

// An empty base or [[no_unique_address]] member may overlap a subobject. Look up
// one address at a time so a large array never needs a per-element map.
bool containsEmpty(Unit& unit, Ty type, Index pos, Ty target, const Token& at) {
    if (pos >= unit.cells(type, at.location)) return false;
    while (type->tag == Tag::Array) {
        type = type->sub;
        pos %= unit.cells(type, at.location);
    }
    if (type->tag != Tag::Record) return false;
    const auto& r = unit.record(type);
    if (!pos && r.type == target) return true;
    for (auto b : r.bases)
        if (pos >= b.offset && containsEmpty(unit, b.type, pos - b.offset, target, at)) return true;
    for (const auto& f : r.fields)
        if (pos >= f.offset && containsEmpty(unit, f.var.type, pos - f.offset, target, at)) return true;
    return false;
}

// Check the entire empty hierarchy, including repeated indirect bases.
bool conflicts(Unit& unit, Base empty, Ty other, Index offset, const Token& at) {
    const auto& rec = unit.record(empty.type);
    if (empty.offset >= offset && containsEmpty(unit, other, empty.offset - offset, rec.type, at))
        return true;
    for (auto b : rec.bases) {
        b.offset += empty.offset;
        if (conflicts(unit, b, other, offset, at)) return true;
    }
    // This record is empty, so every data member must be an overlapping empty object.
    for (const auto& f : rec.fields)
        if (conflicts(unit, {f.var.type, empty.offset + f.offset, f.var.flags.access}, other, offset, at))
            return true;
    return false;
}

Base combine(Base enclosing, Base part) {
    if (part.offset != none) part.offset += enclosing.offset;
    part.access = std::max(part.access, enclosing.access);
    return part;
}
} // namespace

std::optional<Base> Unit::base(Ty derived, Ty target) {
    if (derived->tag == Tag::Record && target->tag == Tag::Record && derived->name != target->name)
        record(derived); // a conversion through bases needs the derived definition
    return static_cast<const Unit&>(*this).base(derived, target);
}

std::optional<Base> Unit::base(Ty derived, Ty target) const {
    if (derived->tag != Tag::Record || target->tag != Tag::Record) return {};
    if (derived->name == target->name) return Base{record(target).type, 0, Access::public_};
    std::optional<Base> result;
    for (auto b : record(derived).bases) {
        if (auto part = base(b.type, target)) {
            if (result) return Base{target, none, Access::private_};
            result = combine(b, *part);
        }
    }
    return result;
}

// Each inheritance edge belongs to the class that declares it. A method
// of D cannot cross B's private edge just because D derives from B. The
// offset identifies the selected path after a qualified lookup in a diamond.
bool Unit::accessibleBase(Ty derived, Base target, const Function* active, Ty context) const {
    if (target.offset == none) return false;
    if (target.access == Access::public_) return true;
    auto visit = [&](auto&& walk, Ty type, Index offset) -> bool {
        if (type->name == target.type->name) return offset == 0;
        for (auto edge : record(type).bases) {
            if (edge.offset > offset || !accessible(type, edge.access, active, context)) continue;
            if (walk(walk, edge.type, offset - edge.offset)) return true;
        }
        return false;
    };
    return visit(visit, derived, target.offset);
}

// A union's member choice is an initialization rule, not a stored tag.
// An explicit initializer suppresses even a different field's default.
const Field* Record::selectedField(E first, const Function* ctor) const {
    if (fields.empty()) return nullptr;
    if (first && (first->form != Form::list || first->member.empty())) return &fields.front();
    const bool named = ctor && !ctor->members.empty();
    for (auto& field : fields) {
        if (first || named) {
            auto& name = first ? first->member : ctor->members.front().first.text;
            if (field.var.name.text == name) return &field;
        } else if (field.var.init) {
            return &field;
        }
    }
    // Value initialization uses the first alternative. A user constructor
    // without an initializer may instead leave every alternative inactive.
    return first || ctor ? nullptr : &fields.front();
}

std::optional<FieldLookup> Record::localField(std::string_view name) const {
    for (const auto& field : fields)
        if (field.var.name.text == name)
            return FieldLookup{&field, type, field.offset, field.var.flags.access};
    if (auto it = usingFields.find(name); it != usingFields.end()) return it->second;
    return {};
}

void Unit::layout(Record& owner) {
    // A derived class inherits a virtual destructor even without spelling
    // one. It needs its own override to destroy members and adjust 'this'
    // from a secondary base back to the complete allocation.
    if (!owner.destructor) {
        for (auto b : owner.bases) {
            if (std::ranges::none_of(record(b.type).virtuals,
                                     [](auto f) { return f->special == Special::destructor; }))
                continue;
            auto name = owner.name;
            name.text = owner.type->name + "::~" + owner.name.text;
            auto self = owner.name;
            self.text = "this";
            auto p = types.pointer(owner.type);
            auto& fn = functions.emplace_back(name, types.function(types.unit, {p}),
                                              std::vector<Variable>{{self, p}}, make(Stmt::block, name),
                                              Flags{}, owner.type, Special::destructor);
            owner.methods.push_back(&fn);
            owner.destructor = owner.implicitDestructor = true;
            break;
        }
    }
    // Each declaring class owns its own virtual slots. An overriding function
    // also replaces the appropriate entries in all affected base subobjects.
    for (auto fn : owner.methods) {
        for (auto& field : owner.fields)
            if (unqualified(*fn) == field.var.name.text)
                fail(fn->name, "member function conflicts with a data member");
        if (!fn->method() || fn->special == Special::constructor) continue;
        bool inherited = false;
        auto check = [&](auto& visit, const Record& part) -> void {
            for (auto slot : part.virtuals) {
                if (!overrides(*fn, *slot)) continue;
                if (slot->flags.final_) fail(fn->name, "overrides a final member");
                if (slot->type->sub != fn->type->sub) (void)covariantResult(*this, *fn, *slot);
                inherited = true;
            }
            for (auto b : part.bases)
                visit(visit, record(b.type));
        };
        for (auto b : owner.bases)
            check(check, record(b.type));
        if (!inherited && fn->flags.override_) fail(fn->name, "function marked override does not override");
        fn->flags.virtual_ |= inherited;
        if (!fn->flags.virtual_) {
            if (fn->flags.pure || fn->flags.final_) fail(fn->name, "expected virtual function");
            continue;
        }
        fn->virtualSlot = Index(owner.virtuals.size());
        owner.virtuals.push_back(fn);
    }
    // Determine abstractness at layout time so a trait query and an
    // eventual instantiation use the same set of remaining pure slots.
    owner.polymorphic = !owner.virtuals.empty();
    if (owner.union_ && owner.polymorphic) fail(owner.name, "a union cannot have virtual functions");
    owner.empty = !owner.union_ && !owner.polymorphic;
    for (auto fn : owner.virtuals)
        if (fn->flags.pure) owner.pureSlots.push_back(fn);
    for (auto edge : owner.bases) {
        auto& parent = record(edge.type);
        owner.polymorphic |= parent.polymorphic;
        owner.empty &= parent.empty;
        for (auto slot : parent.pureSlots)
            if (std::ranges::none_of(owner.virtuals, [&](auto fn) { return overrides(*fn, *slot); }))
                owner.pureSlots.push_back(slot);
    }
    // A raw union copy must never skip a special member operation. Keep
    // this property transitive, including through arrays and nested records.
    owner.plainStorage =
        !owner.constructors && !owner.destructor && !owner.lambda && !owner.polymorphic &&
        owner.bases.empty() &&
        std::ranges::none_of(owner.methods, [](auto fn) { return fn->name.text.ends_with("::operator="); });
    owner.assignableStorage = true;
    // Empty subobjects contribute to the complete extent without advancing
    // the next data address. Only already placed subobjects can conflict.
    Word size = !owner.virtuals.empty(), extent = size;
    std::size_t placedBases = 0, placedFields = 0;
    auto append = [&](Ty type, Index& offset, const Token& where, bool empty) {
        auto element = type;
        while (element->tag == Tag::Array)
            element = element->sub;
        if (element->tag == Tag::Record) {
            owner.mutableStorage |= record(element).mutableStorage;
            owner.depth = std::max(owner.depth, record(element).depth + 1);
            if (owner.depth > 128) fail(where, "excessive subobject nesting");
        }
        const bool nested = element->tag == Tag::Record;
        bool plain = !element->reference() && (!nested || record(element).plainStorage);
        if (owner.union_ && !plain)
            fail(where, "union alternatives require plain storage without references or special members");
        owner.plainStorage &= plain;
        owner.assignableStorage &= !readOnly(element) && (!nested || record(element).assignableStorage);
        const Word width = cells(type, where.location);
        offset = empty || owner.union_ ? 0 : Index(size);
        if (nested && !owner.union_ && offset < extent) {
            auto collision = [&] {
                auto overlaps = [&](Base prev, bool prevEmpty) {
                    if (empty)
                        return conflicts(*this, {type, offset, Access::public_}, prev.type, prev.offset,
                                         where);
                    return prevEmpty && conflicts(*this, prev, type, offset, where);
                };
                for (const auto& prev : std::span(owner.bases).first(placedBases))
                    if (overlaps(prev, record(prev.type).empty)) return true;
                for (const auto& prev : std::span(owner.fields).first(placedFields))
                    if (overlaps({prev.var.type, prev.offset, prev.var.flags.access}, emptyMember(prev.var)))
                        return true;
                return false;
            };
            while (offset < extent && collision())
                offset = std::max(offset + 1, Index(size));
        }
        extent = std::max(extent, offset + width);
        if (extent > 1'000'000) fail(where, "object exceeds storage limit");
        if (!empty) size = offset + width;
    };
    for (auto& b : owner.bases) {
        append(b.type, b.offset, owner.name, record(b.type).empty);
        ++placedBases;
    }
    // Imported names refer to complete base records. Wait until every
    // direct base has its final offset before computing the adjustment.
    for (auto& [name, imported] : owner.usingFields) {
        auto key = owner.type->name + "::" + name;
        if (staticMembers.contains(key) || aliases.contains(key) || owner.usingMethods.contains(name) ||
            functionTemplates.contains(key) ||
            std::ranges::any_of(owner.methods, [&](auto fn) { return fn->name.text == key; }) ||
            std::ranges::any_of(owner.fields, [&](const auto& f) { return f.var.name.text == name; }))
            fail(owner.name, "conflicting data member using-declaration for '" + name + "'");
        auto path = base(owner.type, imported.declaring);
        // A repeated subobject only makes an actual object access
        // ambiguous. The declaration still denotes one field of A.
        imported.offset = path && path->offset != none ? path->offset + imported.field->offset : none;
    }
    // Consecutive bit-fields share a cell, least significant bits first.
    // Padding participates only in layout, never in aggregate member order.
    Index used = 0, slot = 0;
    auto pack = [&](Index width) {
        if (width == 0 || used + width > 64 || owner.union_) used = 0;
        if (!width) return;
        owner.empty = false;
        if (!used) append(types.natural, slot, owner.name, false);
        used += width;
    };
    auto padding = owner.bitPadding.begin();
    auto pad = [&] {
        while (padding != owner.bitPadding.end() && padding->first == placedFields) {
            pack(padding->second);
            ++padding;
        }
    };
    bool hasDefault = false;
    for (auto& field : owner.fields) {
        pad();
        if (field.var.init) {
            if (owner.union_ && hasDefault)
                fail(field.var.name, "multiple default union member initializers");
            hasDefault = true;
            owner.plainStorage = false;
        }
        owner.mutableStorage |= field.var.flags.mutable_;
        if (auto& bits = field.var.bits; bits) {
            pack(bits.width);
            bits.shift = used - bits.width;
            field.offset = slot;
            owner.assignableStorage &= !readOnly(field.var.type);
        } else {
            used = 0;
            const bool empty = emptyMember(field.var);
            owner.empty &= empty;
            append(field.var.type, field.offset, field.var.name, empty);
        }
        ++placedFields;
    }
    pad();
    owner.size = std::max(Index(extent), Index(1));
    ++layoutCount;
}

// Keep the two-word vtable entry and the ordinary indirect-call ABI. Only
// slots needing a nonzero result offset get a forwarding function. A null
// pointer stays null. References always denote a live subobject.
Id Translation::covariantAdapter(Id id, const Function& fn, Index offset) {
    if (!offset) return id;
    auto [entry, fresh] = returnAdapters.try_emplace({id, offset}, Id(result.module.functions.size()));
    if (!fresh) return entry->second;
    auto type = fn.type->sub;
    Generator adapter(*this, "$covariant." + fn.name.text, type);
    auto& body = adapter.f;
    std::vector<Id> inputs;
    for (auto param : fn.type->parameters)
        inputs.push_back(body.parameter(0, wordType(param)));
    auto raw = body.emit(0, {ir::Kind::call, body.result, id, std::move(inputs)});
    auto resultId = type->pointer() ? adapter.adjustPointer(raw, offset) : adapter.offset(raw, offset);
    body.ret(0, resultId);
    result.module.functions.push_back(std::move(body));
    return entry->second;
}

// Every table entry is a pair (one-based function pointer, signed this delta).
// Looking up the final overrider along this specific path matters for repeated
// non-virtual bases: two copies of a common base can dispatch differently.
void Translation::dispatchTables() {
    auto& data = result.module.globals;
    for (auto& [name, mostDerived] : unit.records) {
        if (!mostDerived.size || !layoutDone.insert(name).second) continue;
        if (!mostDerived.polymorphic) continue;
        const auto descriptor = typeInfoAddress(mostDerived.type, mostDerived.name);
        std::vector<std::pair<Record*, Index>> path;
        auto build = [&](auto& visit, Record& part, Index pos) -> void {
            path.emplace_back(&part, pos);
            if (!part.virtuals.empty()) {
                // The vptr still addresses slot zero. Its preceding cell
                // records the dynamic type of this complete object, even
                // for secondary or repeated base subobjects.
                dataCells.push_back(Index(data.size()));
                data.push_back(descriptor);
                tables[name].push_back({pos, Index(data.size() + 1)});
            }
            for (auto slot : part.virtuals) {
                Function* target = nullptr;
                Index position = 0;
                for (auto [owner, offset] : path) {
                    for (auto method : owner->virtuals)
                        if (overrides(*method, *slot)) {
                            target = method;
                            position = offset;
                            break;
                        }
                    if (target) break;
                }
                if (!target) throw std::logic_error("missing virtual slot");
                Id id = none;
                if (!target->flags.pure) {
                    for (auto& choice : functions.at(target->name.text)) {
                        if (choice.syntax == target) id = choice.id;
                    }
                    if (id == none) fail(target->name, "missing virtual function definition");
                    // Offsets are final now, including when the result is
                    // the class whose layout was still being computed.
                    if (target->type->sub != slot->type->sub) {
                        auto path = covariantResult(unit, *target, *slot);
                        id = covariantAdapter(id, *target, path.offset);
                    }
                }
                if (data.size() + 2 > 1'000'000) fail(part.name, "excessive dispatch table storage");
                functionCells.push_back(Index(data.size()));
                data.push_back(id == none ? 0 : Word(id) + 1);
                data.push_back(Word(position) - pos);
            }
            for (auto b : part.bases)
                visit(visit, unit.record(b.type), pos + b.offset);
            path.pop_back();
        };
        build(build, mostDerived, 0);
    }
}

void Generator::installTables(Value object) {
    auto it = tx.tables.find(object.type->name);
    if (it == tx.tables.end()) return;
    for (auto [position, table] : it->second) {
        auto pointer = address(table, true);
        store(offset(object.id, position), pointer);
    }
}

Value Generator::adjust(Value object, Base to, const Token& at) {
    if (to.offset == none) fail(at, "ambiguous base class");
    if (!unit.accessibleBase(object.type, to, active, inDefaultMember ? self.type : staticContext))
        fail(at, "inaccessible base class");
    auto addr = offset(object.id, to.offset);
    subobject(object, addr);
    return {t.qualified(to.type, object.type->readOnly), addr, object.place, object.expiring};
}

Id Generator::adjustPointer(Id pointer, Word delta) {
    if (!delta) return pointer;
    Id adjusted = op(Op::ADD, ir::Type::pointer, {pointer, constant(delta, t.natural)});
    return op(Op::SEL, ir::Type::pointer, {pointer, adjusted, pointer});
}

// A qualified using-declaration names an overload set in the importing
// class. Its functions retain their original identity and storage.
Ty Unit::importingClass(const std::string& name) const {
    auto split = name.rfind("::");
    if (split == std::string::npos) return {};
    auto it = records.find(name.substr(0, split));
    if (it == records.end() || !it->second.usingMethods.contains(name.substr(split + 2))) return {};
    return it->second.type;
}

bool Unit::hasFunctionTemplate(const std::string& name) const {
    if (functionTemplates.contains(name)) return true;
    auto owner = importingClass(name);
    if (!owner) return false;
    auto key = name.substr(owner->name.size() + 2);
    const auto& groups = record(owner).usingMethods.at(key);
    return std::ranges::any_of(groups,
                               [&](auto from) { return hasFunctionTemplate(from.type->name + "::" + key); });
}

// Static declarations need no unique base subobject. Keep mixed overload
// sets unqualified until selection can determine whether they need 'this'.
bool Unit::staticMember(Ty owner, std::string_view name, bool method) const {
    auto full = owner->name + "::" + std::string(name);
    if (!method) return staticMembers.contains(full);
    const auto& rec = record(owner);
    if (rec.usingMethods.contains(std::string(name))) return false;
    bool found = false;
    if (auto group = functionTemplates.find(full); group != functionTemplates.end()) {
        for (const auto& pattern : group->second) {
            auto prefix = std::span(pattern.tokens).first(pattern.head.open);
            if (std::ranges::find(prefix, "static", &Token::text) == prefix.end()) return false;
            found = true;
        }
    }
    for (auto fn : rec.methods) {
        if (fn->name.text != full) continue;
        if (fn->method()) return false;
        found = true;
    }
    return found;
}

// Resolve a name before deciding whether it denotes a data member or a
// callable. Any declaration hides both kinds in its own bases, and sibling
// paths cannot combine a field and a function into an overload set.
std::optional<Base> Unit::memberPath(Ty type, std::string_view name, bool method, const Function* active,
                                     Ty context, const std::function<void()>& charge) {
    if (!type || type->tag != Tag::Record) return {};
    Base root{record(type).type, 0, Access::public_};
    if (auto split = memberSeparator(name); split != std::string_view::npos) {
        auto it = aliases.find(std::string(name.substr(0, split)));
        if (it == aliases.end()) return {};
        auto parent = base(type, it->second);
        if (!parent || parent->offset == none) return parent;
        root = *parent;
        name.remove_prefix(split + 2);
    }
    const std::string key(name);
    std::optional<Base> found;
    bool isMethod = false;
    auto visit = [&](auto&& walk, Base path) -> bool {
        const auto& rec = record(path.type);
        auto full = path.type->name + "::" + key;
        bool callable = (rec.lambda && key == "operator()") || rec.usingMethods.contains(key) ||
                        functionTemplates.contains(full) ||
                        std::ranges::any_of(rec.methods, [&](auto fn) { return fn->name.text == full; });
        if (callable || staticMembers.contains(full) || rec.localField(name)) {
            if (found) {
                if (found->type != path.type || !staticMember(path.type, name, callable)) return false;
                // Keep any accessible path to the same static declaration.
                if (accessibleBase(type, *found, active, context)) return true;
            }
            found = path;
            isMethod = callable;
            return true;
        }
        for (auto edge : rec.bases) {
            if (charge) charge();
            if (!walk(walk, combine(path, edge))) return false;
        }
        return true;
    };
    if (!visit(visit, root)) return Base{found->type, none, Access::private_};
    return isMethod == method ? found : std::nullopt;
}

// A call without an object still performs class member lookup. Resolve
// the written qualifier once, or start from the surrounding static scope.
// Overload resolution must still reject a selected non-static method.
bool Unit::qualifyClassCall(Token& name, const Function* active, Ty context, bool substituting,
                            const std::function<void()>& charge) {
    auto start = context ? context : active ? active->owner : nullptr;
    std::string_view key = name.text;
    if (auto split = memberSeparator(key); split != std::string_view::npos) {
        auto it = records.find(name.text.substr(0, split));
        if (it == records.end()) return false;
        start = it->second.type;
        key.remove_prefix(split + 2);
    } else {
        // A closure may refer to static members without capturing this.
        while (start && record(start).lexicalFunction)
            start = record(start).lexicalFunction->owner;
    }
    if (!start) return false;
    auto path = memberPath(start, key, true, active, context, charge);
    if (!path) return false;
    if (path->offset == none) rejectOperand(substituting, name, "ambiguous member function");
    if (!accessibleBase(start, *path, active, context))
        rejectOperand(substituting, name, "inaccessible base class");
    name.text = path->type->name + "::" + std::string(key);
    return true;
}

std::optional<Base> Generator::memberOwner(Ty type, const std::string& name, bool method) const {
    auto result = unit.memberPath(type, name, method, active, inDefaultMember ? self.type : staticContext);
    tx.synchronize();
    return result;
}

Value Generator::resolve(Value object, Token& name, bool method) {
    auto owner = memberOwner(object.type, name.text, method);
    if (!owner) fail(name, "unknown class member '" + name.text + "'");
    if (auto pos = memberSeparator(name.text); pos != std::string::npos) name.text.erase(0, pos + 2);
    return adjust(object, *owner, name);
}

} // namespace advcc::cpp
