#pragma once
#include <vulkan/vulkan.h>
#include <string>
namespace pictor_fbx_viewer {
void bake_walk_lighting(VkDevice device,VkQueue queue,VkCommandPool pool,VkBuffer buffer,
                        uint32_t vertices,const std::string& shader);
}
