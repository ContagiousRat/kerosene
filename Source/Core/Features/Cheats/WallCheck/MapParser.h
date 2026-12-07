#pragma once

#include <cstddef>
#include <vector>

#include "Engine/Engine.h"

namespace MapParser {

    void RunService();
    void Scan();
    void Clear();

    
    
    bool Is_Visible(const SDK::Vector3& start, const SDK::Vector3& end);

    
    std::size_t Count();

    
    struct Map_Dot
    {
        float x = 0.f;
        float z = 0.f;
        float r = 0.f;
    };

    
    
    void Query_Dots(std::vector<Map_Dot>& out, float min_radius = 3.f,
        std::size_t max_count = 2000);

}
