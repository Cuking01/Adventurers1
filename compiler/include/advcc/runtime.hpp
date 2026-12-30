#pragma once

#include "advcc/image.hpp"

#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace advcc {

using Binding = adventure::vm::SystemCall;

enum class Phase { idle, initialization, decision };

// One persistent instance per script. The host calls initialize even when
// the image has no dynamic initializer, then run for each decision.
class Instance {
  public:
    explicit Instance(Image image, adventure::vm::Options options = {}, std::vector<Binding> bindings = {});
    // Shared registry, independent non-owning host context for this script.
    Instance(Image image, adventure::vm::Options options,
             std::shared_ptr<const adventure::vm::CallTable> table, void* context);

    // Idempotent. Any execution fault is permanent and blocks later runs.
    [[nodiscard]] adventure::vm::Result initialize(std::optional<ir::Index> budget = {});
    [[nodiscard]] adventure::vm::Result run(std::span<const ir::Word> args = {});

    [[nodiscard]] Phase phase() const { return phase_; }
    [[nodiscard]] std::optional<ir::Word> result() const { return result_; }
    [[nodiscard]] std::span<const ir::Word> memory() const { return machine_.memory(); }

  private:
    ir::Id initializer_;
    ir::Index budget_;
    std::size_t arguments_;
    bool hasResult_;
    Phase phase_ = Phase::idle;
    std::optional<adventure::vm::Result> initialization_;
    std::optional<ir::Word> result_;
    adventure::vm::Machine machine_;
};

} // namespace advcc
