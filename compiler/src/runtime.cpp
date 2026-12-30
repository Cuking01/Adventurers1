#include "advcc/runtime.hpp"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace advcc {
namespace {
namespace vm = adventure::vm;

bool valid(ir::Type result, const std::vector<ir::Type>& args) {
    return result >= ir::Type::unit && result <= ir::Type::mask &&
           std::all_of(args.begin(), args.end(),
                       [](auto type) { return type > ir::Type::unit && type <= ir::Type::mask; });
}

vm::Program checkedProgram(Image& image) {
    auto& p = image.program;
    if (p.entry >= p.functions.size() || !valid(image.result, image.arguments) ||
        image.arguments.size() + (image.result != ir::Type::unit) > p.functions[p.entry].slots)
        throw std::invalid_argument("invalid entry ABI");
    if (image.initializer != ir::none &&
        (image.initializer >= p.functions.size() ||
         (image.initializer == p.entry && (!image.arguments.empty() || image.result != ir::Type::unit))))
        throw std::invalid_argument("invalid initializer");
    return std::move(p);
}

struct Active {
    Phase& phase;
    Active(Phase& state, Phase next) : phase(state) { phase = next; }
    ~Active() { phase = Phase::idle; }
};

} // namespace

Instance::Instance(Image image, vm::Options options, std::vector<Binding> bindings)
    : initializer_(image.initializer), budget_(options.budget), arguments_(image.arguments.size()),
      hasResult_(image.result != ir::Type::unit),
      machine_(checkedProgram(image), options, std::move(bindings)) {}

Instance::Instance(Image image, vm::Options options, std::shared_ptr<const vm::CallTable> table, void* context)
    : initializer_(image.initializer), budget_(options.budget), arguments_(image.arguments.size()),
      hasResult_(image.result != ir::Type::unit),
      machine_(checkedProgram(image), options, std::move(table), context) {}

vm::Result Instance::initialize(std::optional<ir::Index> budget) {
    if (machine_.failure()) return *machine_.failure();
    if (phase_ != Phase::idle) return {vm::Fault::reentry, 0, 0};
    if (initialization_) return *initialization_;
    Active guard(phase_, Phase::initialization);
    const auto limit = budget.value_or(budget_);
    // If the host throws after a partial initialization, never retry it.
    initialization_ = vm::Result{vm::Fault::host, 0, 0};
    initialization_ = initializer_ == ir::none ? vm::Result{vm::Fault::none, 0, limit}
                                               : machine_.invoke(initializer_, limit);
    return *initialization_;
}

vm::Result Instance::run(std::span<const ir::Word> args) {
    if (machine_.failure()) return *machine_.failure();
    if (phase_ != Phase::idle) return {vm::Fault::reentry, 0, 0};
    if (!initialization_) throw std::logic_error("initialize the script before calling run");
    if (!*initialization_) return *initialization_;
    result_.reset();
    if (args.size() != arguments_) throw std::invalid_argument("entry argument count mismatch");
    Active guard(phase_, Phase::decision);
    auto frame = machine_.entryFrame();
    // Arguments can be a slice of memory() overlapping the entry frame.
    if (!args.empty()) std::memmove(frame.data() + hasResult_, args.data(), args.size_bytes());
    auto status = machine_.execute();
    if (status && hasResult_) result_ = frame[0];
    return status;
}
} // namespace advcc
