#include "advcc/ir.hpp"
#include "advcc/analysis.hpp"

#include "opcodes.hpp"

#include <sstream>
#include <string_view>

namespace advcc::ir {
namespace {
std::string_view typeName(Type type) {
    switch (type) {
    case Type::unit:
        return "void";
    case Type::i64:
        return "i64";
    case Type::u64:
        return "u64";
    case Type::f64:
        return "f64";
    case Type::pointer:
        return "ptr";
    case Type::mask:
        return "mask";
    }
    return "?";
}

void printNode(std::ostream& out, const Node& n) {
    switch (n.kind) {
    case Kind::constant:
        out << "const 0x" << std::hex << n.data << std::dec;
        break;
    case Kind::local:
        out << "local " << n.data;
        break;
    case Kind::global:
        out << "global @" << n.data;
        break;
    case Kind::function:
        out << "function f" << n.data;
        break;
    case Kind::compute:
        out << adventure::vm::signature(n.op).name;
        if (adventure::vm::usesBitField(n.op))
            out << " #" << adventure::vm::fieldPosition(Index(n.data)) << " #"
                << adventure::vm::fieldWidth(Index(n.data));
        if (n.op == Op::LOP3 || n.op == Op::GREV || n.op == Op::FRINT) out << " #" << n.data;
        break;
    case Kind::load:
        out << "load";
        break;
    case Kind::store:
        out << "store";
        break;
    case Kind::call:
        out << "call f" << n.data;
        break;
    case Kind::callIndirect:
        out << "call.indirect";
        break;
    case Kind::system:
        out << "sys";
        break;
    case Kind::parameter:
        out << "param " << n.data;
        break;
    }
    for (Id id : n.inputs)
        out << " %" << id;
}
} // namespace

std::string dump(const Module& module) {
    std::ostringstream out;
    out << "entry f" << module.entry << ", globals " << module.globals.size() << '\n';
    auto edge = [&](const Edge& e) {
        out << " b" << e.block << "(";
        for (std::size_t i = 0; i < e.arguments.size(); ++i)
            out << (i == 0 ? "%" : ", %") << e.arguments[i];
        out << ")";
    };
    for (Id i = 0; i < module.functions.size(); ++i) {
        const auto& f = module.functions[i];
        out << "f" << i << " " << f.name << " -> " << typeName(f.result) << ", locals " << f.locals << "\n";
        const CFG cfg(f);
        for (Id b = 0; b < f.blocks.size(); ++b) {
            const auto& block = f.blocks[b];
            out << "b" << b << "(";
            // Optimizations only maintain SSA uses in reachable blocks.
            // Keep dead block numbers without printing stale definitions.
            if (cfg.position[b] == none) {
                out << "):\n  unreachable\n";
                continue;
            }
            for (std::size_t j = 0; j < block.parameters.size(); ++j) {
                const Id id = block.parameters[j];
                out << (j == 0 ? "%" : ", %") << id << ":" << typeName(f.nodes.at(id).type);
            }
            out << "):\n";
            for (const auto id : block.code) {
                const auto& node = f.nodes.at(id);
                out << "  ";
                if (node.type != Type::unit) out << "%" << id << ":" << typeName(node.type) << " = ";
                printNode(out, node);
                out << '\n';
            }
            const auto& t = block.end;
            switch (t.kind) {
            case End::missing:
                out << "  unreachable";
                break;
            case End::jump:
                out << "  jump";
                edge(t.yes);
                break;
            case End::branch:
                out << "  branch %" << t.value;
                edge(t.yes);
                edge(t.no);
                break;
            case End::ret:
                out << "  return";
                if (t.value != none) out << " %" << t.value;
                break;
            case End::trap:
                out << "  trap %" << t.value;
                break;
            }
            out << '\n';
        }
    }
    return out.str();
}
} // namespace advcc::ir
