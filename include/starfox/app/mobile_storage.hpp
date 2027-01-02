#pragma once
#include <filesystem>
#include <stdexcept>

namespace starfox::app {
// Mobile campaign data remains beneath the platform's writable app directory.
// Resolve existing links before comparing components; string prefixes confuse
// a sibling such as "files-other" with the actual "files" directory.
inline std::filesystem::path mobile_data_directory(
    const std::filesystem::path& root,const std::filesystem::path& requested) {
    if(!root.is_absolute() || !requested.is_absolute())
        throw std::invalid_argument("Mobile data directories must be absolute");
    auto base=std::filesystem::weakly_canonical(root);
    if(base.filename().empty() && base!=base.root_path())base=base.parent_path();
    const auto target=std::filesystem::weakly_canonical(requested);
    auto child=target.begin();
    for(auto parent=base.begin();parent!=base.end();++parent,++child)
        if(child==target.end() || *parent!=*child)
            throw std::invalid_argument("Mobile campaign data must remain inside app storage");
    return target;
}
}
