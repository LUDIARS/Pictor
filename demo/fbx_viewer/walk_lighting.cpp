#include "walk_lighting.h"
#include <fstream>
#include <vector>
#include <stdexcept>
#include <algorithm>

namespace pictor_fbx_viewer {
namespace {
/// @implements SPEC-PC-GLB-WALK
void check(VkResult result){if(result!=VK_SUCCESS)throw std::runtime_error("walk lighting compute failed");}
struct Resources {
    VkDevice d;
    VkDescriptorSetLayout setLayout{};
    VkDescriptorPool descriptors{};
    VkPipelineLayout layout{};
    VkPipeline pipeline{};
    VkShaderModule module{};
    VkCommandPool pool{};
    VkCommandBuffer command{};
    /// @implements SPEC-PC-GLB-WALK
    ~Resources(){
        if(command)vkFreeCommandBuffers(d,pool,1,&command);
        if(pipeline)vkDestroyPipeline(d,pipeline,nullptr);
        if(layout)vkDestroyPipelineLayout(d,layout,nullptr);
        if(module)vkDestroyShaderModule(d,module,nullptr);
        if(descriptors)vkDestroyDescriptorPool(d,descriptors,nullptr);
        if(setLayout)vkDestroyDescriptorSetLayout(d,setLayout,nullptr);
    }
};
}
/// @implements SPEC-PC-GLB-WALK
void bake_walk_lighting(VkDevice d,VkQueue queue,VkCommandPool pool,VkBuffer buffer,
                        uint32_t vertices,const std::string& shader){
    Resources r{d};r.pool=pool;
    std::ifstream file(shader,std::ios::binary|std::ios::ate);
    const auto size=file.tellg();
    if(size<4 || size>16*1024*1024 || size%4)throw std::runtime_error("invalid walk compute shader");
    std::vector<uint32_t> words(static_cast<size_t>(size)/4);file.seekg(0);
    if(!file.read(reinterpret_cast<char*>(words.data()),size))throw std::runtime_error("truncated walk compute shader");
    VkShaderModuleCreateInfo module{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    module.codeSize=words.size()*4;module.pCode=words.data();check(vkCreateShaderModule(d,&module,nullptr,&r.module));
    VkDescriptorSetLayoutBinding binding{0,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
    VkDescriptorSetLayoutCreateInfo sl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    sl.bindingCount=1;sl.pBindings=&binding;check(vkCreateDescriptorSetLayout(d,&sl,nullptr,&r.setLayout));
    VkDescriptorPoolSize poolSize{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1};
    VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dp.maxSets=1;dp.poolSizeCount=1;dp.pPoolSizes=&poolSize;check(vkCreateDescriptorPool(d,&dp,nullptr,&r.descriptors));
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool=r.descriptors;alloc.descriptorSetCount=1;alloc.pSetLayouts=&r.setLayout;
    VkDescriptorSet set;check(vkAllocateDescriptorSets(d,&alloc,&set));
    VkDescriptorBufferInfo bi{buffer,0,VK_WHOLE_SIZE};
    VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    wr.dstSet=set;wr.descriptorCount=1;wr.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;wr.pBufferInfo=&bi;
    vkUpdateDescriptorSets(d,1,&wr,0,nullptr);
    VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT,0,8};
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl.setLayoutCount=1;pl.pSetLayouts=&r.setLayout;pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&range;
    check(vkCreatePipelineLayout(d,&pl,nullptr,&r.layout));
    VkComputePipelineCreateInfo pc{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    pc.layout=r.layout;pc.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    pc.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;pc.stage.module=r.module;pc.stage.pName="main";
    check(vkCreateComputePipelines(d,VK_NULL_HANDLE,1,&pc,nullptr,&r.pipeline));
    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ca.commandPool=pool;ca.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;ca.commandBufferCount=1;
    check(vkAllocateCommandBuffers(d,&ca,&r.command));
    for(uint32_t start=0;start<vertices;start+=4096){
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(r.command,&begin));
        vkCmdBindPipeline(r.command,VK_PIPELINE_BIND_POINT_COMPUTE,r.pipeline);
        vkCmdBindDescriptorSets(r.command,VK_PIPELINE_BIND_POINT_COMPUTE,r.layout,0,1,&set,0,nullptr);
        uint32_t args[2]={start,std::min(vertices,start+4096)};
        vkCmdPushConstants(r.command,r.layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(args),args);
        vkCmdDispatch(r.command,(args[1]-start+63)/64,1,1);
        VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        barrier.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;barrier.dstAccessMask=VK_ACCESS_HOST_READ_BIT|VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(r.command,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_PIPELINE_STAGE_HOST_BIT|VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,0,1,&barrier,0,nullptr,0,nullptr);
        check(vkEndCommandBuffer(r.command));
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount=1;submit.pCommandBuffers=&r.command;check(vkQueueSubmit(queue,1,&submit,VK_NULL_HANDLE));
        check(vkQueueWaitIdle(queue));check(vkResetCommandBuffer(r.command,0));
    }
}
}
