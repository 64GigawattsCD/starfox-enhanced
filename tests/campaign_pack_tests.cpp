#include "starfox/campaign/pack.hpp"
#include <iostream>

namespace {
void check(bool ok) {if(!ok) throw std::runtime_error("campaign pack assertion failed");}
template<class F> void rejected(F f) {
    bool failed=false;try {f();}catch(const std::runtime_error&) {failed=true;}
    check(failed);
}
void word(std::vector<std::uint8_t>& out,std::uint32_t n) {
    for(unsigned i=0;i<4;++i) out.push_back(static_cast<std::uint8_t>(n>>(8*i)));
}
void text(std::vector<std::uint8_t>& out,std::string_view value) {
    word(out,static_cast<std::uint32_t>(value.size()));out.insert(out.end(),value.begin(),value.end());
}
std::vector<std::uint8_t> encoded(const std::vector<std::uint8_t>& image,std::string_view id="test") {
    std::vector<std::uint8_t> out{'S','F','E','C','P','K','0','1'};
    word(out,123);word(out,starfox::assets::crc32(image));word(out,static_cast<std::uint32_t>(image.size()));
    word(out,1);word(out,1);text(out,id);text(out,"Test");text(out,"LEVEL1_1");
    word(out,1);word(out,2);word(out,1);out.push_back(image[2]);out.push_back(5);
    word(out,starfox::assets::crc32(out));return out;
}
}
int main(int argc,char** argv) try {
    if(argc==2) {
        const auto pack=starfox::campaign::load(argv[1]);
        std::cout<<pack.id<<" patches="<<pack.patches.size()<<'\n';return 0;
    }
    const std::vector<std::uint8_t> source{0x70,1,0xfc,3,4,5,6,0xaa};
    const auto bytes=encoded(source);
    const auto pack=starfox::campaign::decode(bytes);
    auto image=source;
    starfox::campaign::apply(pack,image,123);
    check(image[2]==5);image[2]=source[2];check(image==source);
    rejected([&]{starfox::campaign::apply(pack,image,124);});check(image==source);
    auto forged=pack;forged.patches.push_back({7,{0xbb},{0xcc}});
    rejected([&]{starfox::campaign::apply(forged,image,123);});check(image==source);
    forged=pack;forged.patches.push_back(pack.patches[0]);
    rejected([&]{starfox::campaign::apply(forged,image,123);});check(image==source);
    forged=pack;forged.patches[0].offset=999;
    rejected([&]{starfox::campaign::apply(forged,image,123);});check(image==source);
    for(std::size_t length=0;length<bytes.size();++length)
        rejected([&]{(void)starfox::campaign::decode(std::span(bytes).first(length));});
    auto corrupt=bytes;corrupt[20]^=1;
    rejected([&]{(void)starfox::campaign::decode(corrupt);});
    rejected([&]{(void)starfox::campaign::decode(encoded(source,"../escape"));});
    auto trailing=bytes;trailing.resize(bytes.size()-4);trailing.push_back(0);
    word(trailing,starfox::assets::crc32(trailing));
    rejected([&]{(void)starfox::campaign::decode(trailing);});
    std::cout<<"Campaign pack checks passed\n";return 0;
}catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
