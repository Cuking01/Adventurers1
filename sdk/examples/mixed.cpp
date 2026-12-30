#include <adv/battle.hpp>
#include <adv/heroes/copper.hpp>
#include <adv/heroes/ice.hpp>
#include <adv/heroes/sunshine.hpp>

// Same priorities as simulator/mixed.cpp. Only the winner submits an action.
struct Choice {
    unsigned priority;
    game::Action best;
    unsigned enemies;

    void offer(game::Action action, unsigned score) {
        if (score > priority && action.canCast().value_or(0)) {
            priority = score;
            best = action;
        }
    }
    void single(game::Skill skill, unsigned score, unsigned prey = game::none) {
        if (score <= priority) return;
        unsigned chosen = game::none;
        double lowest = 0;
        for (unsigned i = 0; i < enemies; ++i) {
            unsigned target = game::enemy + i;
            if (!skill.canCast(target).value_or(0)) continue;
            if (target == prey) { chosen = target; break; }
            double hp = game::Hero(target).hp().value();
            if (chosen == game::none || hp < lowest) {
                chosen = target;
                lowest = hp;
            }
        }
        if (chosen != game::none) offer(skill.action(chosen), score);
    }
};

void decide() {
    Choice c{};
    c.enemies = game::count(1).value();
    auto allies = game::roster(0).value();
    for (unsigned i = 0; i < allies.size; ++i) {
        game::Hero hero(allies.ids[i]);
        if (!hero.alive().value()) continue;
        if (hero.is<game::copper::Hero>()) {
            auto guard = hero.as<game::copper::Hero>().value();
            c.offer(guard.taunt().action(), 92);
            bool tough = guard.fortitude().value().valid();
            if (guard.gale().rank().value() == 2 && tough)
                c.offer(guard.gale().action(game::enemy), 84);
            c.single(guard.charge(), 60);
            if (guard.charge().remaining().value() > 0) {
                if (tough) c.offer(guard.gale().action(game::enemy), 58);
                c.single(guard.sword(), 25);
            }
        } else if (hero.is<game::ice::Hero>()) {
            auto mage = hero.as<game::ice::Hero>().value();
            auto ult = mage.ultimate();
            c.offer(ult.action(), 96);
            if (ult.remaining().value() == 0 && mage.mp().value() >= ult.cost().value().mp)
                continue;
            unsigned live = 0;
            for (unsigned j = 0; j < c.enemies && j < 3; ++j)
                live += game::Hero(game::enemy + j).alive().value();
            if (live > 1) c.offer(mage.iceRain().action(game::enemy), 72);
            c.single(mage.frostBolt(), 66);
            c.single(mage.staff(), 22);
        } else if (hero.is<game::sunshine::Hero>()) {
            auto hunter = hero.as<game::sunshine::Hero>().value();
            auto buff = hero.find(unsigned(game::Status::Stealth), hero.id()).value();
            bool hidden = buff.valid();
            if (!hidden) c.offer(hunter.conceal().action(), 94);
            auto prey = hunter.prey().value();
            if (prey == game::none) c.single(hunter.hunt(), 90);
            if (hidden && buff.info().value().expires > game::tick() + 8 &&
                hunter.potential().value() < hunter.spendLimit().value()) continue;
            c.single(hunter.assassinate(), hidden ? 100 : 68, prey);
            c.single(hunter.dagger(), hidden ? 99 : 30, prey);
        }
    }
    if (c.priority) c.best.cast();
}
