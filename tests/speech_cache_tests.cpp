#include "starfox/audio/speech_cache.hpp"
#include <fstream>
#include <array>
#include <iostream>
using namespace starfox::audio;
void check(bool value){if(!value)throw std::runtime_error("Speech cache assertion failed");}
template<class F>void rejects(F call){bool caught=false;try{call();}catch(const std::invalid_argument&){caught=true;}check(caught);}
void word(std::vector<std::uint8_t>& out,std::uint32_t value,unsigned size){for(unsigned i=0;i<size;++i)out.push_back(static_cast<std::uint8_t>(value>>(8*i)));}
void text(std::vector<std::uint8_t>& out,std::string_view value){word(out,static_cast<unsigned>(value.size()),2);out.insert(out.end(),value.begin(),value.end());}
void seal(std::vector<std::uint8_t>& out){word(out,starfox::assets::crc32(out),4);}
int main(int argc,char** argv) try {
    if(argc==2) { // Cross-language fixture compiled by the Python cache tool.
        std::ifstream file(argv[1],std::ios::binary);const std::vector<std::uint8_t> data{std::istreambuf_iterator<char>(file),{}};
        const auto cache=decode_speech_cache(data,{"fixture",1,123,0});check(cache.find("formation","STAY TOGETHER!")!=nullptr);
        std::cout<<"Python cache decoded\n";return 0;
    }
    std::vector<std::uint8_t> bytes{'S','F','E','V','O','I','C','E','1'};text(bytes,"fixture");word(bytes,1,4);word(bytes,123,4);word(bytes,0,4);
    word(bytes,1,2);text(bytes,"leader");text(bytes,"Original radio voice");word(bytes,1,2);
    text(bytes,"formation");const auto line_at=bytes.size()+2;text(bytes,"STAY TOGETHER!");
    const auto profile_at=bytes.size()+2;text(bytes,"leader");const auto priority_at=bytes.size();word(bytes,2,1);const auto frames_at=bytes.size();word(bytes,3,4);
    word(bytes,32767,2);word(bytes,32768,2);word(bytes,100,2);seal(bytes);
    const SpeechIdentity identity{"fixture",1,123,0};const auto cache=decode_speech_cache(bytes,identity);
    const auto* clip=cache.find("formation","STAY TOGETHER!");check(clip && !cache.find("formation","STALE") && !cache.find("missing","STAY TOGETHER!"));
    for(std::size_t n=0;n<bytes.size();++n)rejects([&]{decode_speech_cache(std::span{bytes}.first(n),identity);});
    auto foreign=identity;++foreign.revision;rejects([&]{decode_speech_cache(bytes,foreign);});
    auto bad=bytes;bad.back()^=1;rejects([&]{decode_speech_cache(bad,identity);});
    bad=bytes;bad.resize(bad.size()-4);bad.push_back(0);seal(bad);rejects([&]{decode_speech_cache(bad,identity);});
    for(const auto [at,value]:{std::pair{line_at,0U},{profile_at,unsigned('x')},{priority_at,4U},{frames_at,255U}}) {
        bad=bytes;bad.resize(bad.size()-4);bad[at]=static_cast<std::uint8_t>(value);seal(bad);
        rejects([&]{decode_speech_cache(bad,identity);});
    }
    SpeechPlayer player;check(player.trigger(*clip));std::array<std::int16_t,2> frame{100,100};
    player.mix(frame,100,true);check(frame[0]==100 && player.cursor()==0);
    player.mix(frame,100);check(frame[0]==32767 && frame[1]==32767 && player.cursor()==1);
    auto low=*clip;low.priority=1;check(!player.trigger(low) && player.cursor()==1);
    frame={-100,-100};player.mix(frame,100);check(frame[0]==-32768 && player.active());
    frame={0,0};player.mix(frame,50);check(frame[0]==50 && frame[1]==50 && !player.active());
    player.trigger(*clip);player.mix(frame,0);check(player.cursor()==1);check(player.trigger(*clip) && player.cursor()==0);
    player.cancel();check(!player.active());
    auto empty=*clip;empty.samples.clear();check(!player.trigger(empty));
    std::cout<<"Speech cache bounds, identity, exact text, pause, priority and saturation passed\n";return 0;
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
