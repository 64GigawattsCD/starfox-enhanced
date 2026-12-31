#pragma once
#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>
namespace starfox::simulation {
struct ArenaBossPhase {
    std::uint16_t id{},health{},windup{},recovery{},speed{},spread{};
    std::uint8_t shots{1};
    bool recovery_only{};
    bool operator==(const ArenaBossPhase&) const = default;
};
struct ArenaBossProgram {
    std::vector<ArenaBossPhase> phases;
    void validate() const {
        if(phases.empty() || phases.size()>8)throw std::invalid_argument("boss needs 1..8 phases");
        for(unsigned i=0;i<phases.size();++i) {
            const auto& p=phases[i];
            if(!p.id || !p.health || p.health>4096 || !p.windup || p.windup>120
                || !p.recovery || p.recovery>120 || !p.speed || p.speed>128
                || (p.shots!=1 && p.shots!=3 && p.shots!=5) || p.spread>512
                || (p.shots==1)!=(p.spread==0) || (i && p.health>=phases[i-1].health))
                throw std::invalid_argument("invalid arena boss phase");
            for(unsigned j=0;j<i;++j)if(phases[j].id==p.id)throw std::invalid_argument("duplicate boss phase ID");
        }
    }
    [[nodiscard]] unsigned phase_at(unsigned health) const noexcept {
        unsigned index=0;while(index+1<phases.size() && health<=phases[index+1].health)++index;return index;
    }
    bool operator==(const ArenaBossProgram&) const = default;
};
enum class ArenaBossStage : std::uint8_t {ready,windup,recovery};
struct ArenaBossRuntime {
    std::uint8_t phase{};
    ArenaBossStage stage{ArenaBossStage::ready};
    std::uint8_t locked_player{2};
    std::array<std::int32_t,3> aim{};
    bool operator==(const ArenaBossRuntime&) const = default;
};
// Content identity for input recordings, not authentication.
inline std::string arena_boss_replay_identity(const ArenaBossProgram& program) {
    program.validate();std::uint64_t value=14695981039346656037ULL;
    const auto word=[&](unsigned v) {for(unsigned i=0;i<4;++i){value^=static_cast<std::uint8_t>(v>>(i*8));value*=1099511628211ULL;}};
    word(static_cast<unsigned>(program.phases.size()));
    for(const auto& p:program.phases) {word(p.id);word(p.health);word(p.windup);word(p.recovery);word(p.speed);word(p.spread);word(p.shots);word(p.recovery_only);}
    return "ALL_RANGE_PROGRAM_V1_"+std::to_string(value);
}
inline ArenaBossProgram pulse_sentry_program() {
    return {{{1,360,16,20,32,0,1,true},{2,240,12,16,40,128,3,true},{3,120,8,12,48,128,5,true}}};
}
}
