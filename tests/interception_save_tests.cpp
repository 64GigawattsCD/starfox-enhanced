#include "starfox/simulation/interception_save.hpp"
#include <stdexcept>
using namespace starfox::simulation;
namespace {
void check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
template<class F> void rejects(F call){bool caught=false;try{call();}catch(const std::invalid_argument&){caught=true;}check(caught,"invalid interception bytes accepted");}
void reseal(std::vector<std::uint8_t>& bytes) {
    std::uint64_t sum=14695981039346656037ULL;
    for(std::size_t i=0;i<bytes.size()-8;++i){sum^=bytes[i];sum*=1099511628211ULL;}
    for(unsigned i=0;i<8;++i)bytes[bytes.size()-8+i]=static_cast<std::uint8_t>(sum>>(i*8));
}
}
// Called for both ordinary combat and a partially damaged shield encounter.
void check_interception_save(const InterceptionSessionState& state) {
    constexpr std::uint32_t manifest=0x12345678;
    const auto bytes=encode_interception_save(state,manifest);
    check(bytes[16]==0x78 && bytes[17]==0x56 && bytes[18]==0x34 && bytes[19]==0x12,"interception manifest endian changed");
    check(decode_interception_save(bytes,manifest)==state,"interception binary round trip lost state");
    check(encode_interception_save(decode_interception_save(bytes,manifest),manifest)==bytes,"interception encoding not canonical");
    for(std::size_t size=0;size<bytes.size();++size)rejects([&]{decode_interception_save(std::span{bytes}.first(size),manifest);});
    rejects([&]{decode_interception_save(bytes,manifest+1);});
    unsigned shift=bytes[8]>=2?2:0;
    if(state.strategy.definition.crew) {
        shift+=3;
        for(const auto& name:state.strategy.definition.crew->names)shift+=1+static_cast<unsigned>(name.size());
    }
    auto bad=bytes;bad[8]=255;rejects([&]{decode_interception_save(bad,manifest);});
    bad=bytes;bad[12]=255;rejects([&]{decode_interception_save(bad,manifest);});
    bad=bytes;bad.back()^=1;rejects([&]{decode_interception_save(bad,manifest);});
    bad=bytes;bad[46+shift]=65;reseal(bad);rejects([&]{decode_interception_save(bad,manifest);});
    const auto mission_count=47+shift+20*state.strategy.definition.threats.size();
    bad=bytes;bad[mission_count]=0;reseal(bad);rejects([&]{decode_interception_save(bad,manifest);});
    bad=bytes;for(unsigned i=0;i<4;++i)bad[mission_count+3+i]=255;reseal(bad);
    rejects([&]{decode_interception_save(bad,manifest);});
    bad=bytes;bad.insert(bad.end()-8,0);const auto length=bad.size()-32;
    for(unsigned i=0;i<4;++i)bad[20+i]=static_cast<std::uint8_t>(length>>(i*8));reseal(bad);
    rejects([&]{decode_interception_save(bad,manifest);});
    bad.resize(interception_save_limit+1);rejects([&]{decode_interception_save(bad,manifest);});
    if(shift) {
        bad=bytes;bad[24]=255;reseal(bad);rejects([&]{decode_interception_save(bad,manifest);});
        if(bytes[8]==2){bad=bytes;bad[24]=bad[25]=0;reseal(bad);rejects([&]{decode_interception_save(bad,manifest);});}
    }
    if(state.strategy.definition.crew) {
        for(const auto [offset,value]:{std::pair<unsigned,unsigned>{26,2},{27,0},{27,13},{28,33},{24+shift-1,255}}) {
            bad=bytes;bad[offset]=static_cast<std::uint8_t>(value);reseal(bad);rejects([&]{decode_interception_save(bad,manifest);});
        }
    }
    auto invalid=state;invalid.strategy.home_health=65535;rejects([&]{encode_interception_save(invalid,manifest);});
    invalid=state;invalid.missions[0].id=0;rejects([&]{encode_interception_save(invalid,manifest);});
}
