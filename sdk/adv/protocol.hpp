#pragma once

namespace game {
enum class SysStatus : unsigned {
    Success, BufferTooSmall, InvalidUnit, InvalidArgument, InvalidHandle, TypeMismatch,
    InvalidPhase, IllegalAction, AlreadySubmitted, Unsupported, NoProposal
};
namespace sys {
inline constexpr unsigned tick = 0, limit = 1, first = 2, count = 3, roster = 4, random = 5, debug = 6;
inline constexpr unsigned type = 0x100, alive = 0x101, hp = 0x102, mp = 0x103, ap = 0x104,
    maxHp = 0x105, maxMp = 0x106, maxAp = 0x107, stat = 0x108, baseStat = 0x109,
    resources = 0x10a, stats = 0x10b;
inline constexpr unsigned rank = 0x200, remaining = 0x201, lastCast = 0x202,
    baseCost = 0x203, cost = 0x204, info = 0x205;
inline constexpr unsigned buffCount = 0x300, buffs = 0x301, valid = 0x302, buff = 0x303,
    has = 0x304, find = 0x305;
inline constexpr unsigned target = 0x500, check = 0x501, submit = 0x502, reason = 0x503;
inline constexpr unsigned propose = 0x504, hasProposal = 0x505, clearProposal = 0x506, commit = 0x507;
inline constexpr unsigned hero = 0x1000, skill = 0x2000;
}
}
