// SPDX-License-Identifier: GPL-3.0-or-later
// Explicit Vulkan compute backend, not GL translation. Coherent mapped memory
// for initial correctness testing; one descriptor set per recorded dispatch.
#pragma once
#include <vulkan/vulkan.h>
#include <array>
#include <vector>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <cstdint>
namespace azvk {
class Compute {
    static constexpr unsigned slots=9, maxSets=32;
    struct Buffer {VkBuffer b=VK_NULL_HANDLE;VkDeviceMemory m=VK_NULL_HANDLE;void* p=nullptr;VkDeviceSize n=0;};
    std::array<Buffer,16> buffers{};
    std::array<unsigned,slots> bindings{};
    std::array<VkPipeline,33> pipelines{};
    VkInstance instance=VK_NULL_HANDLE;VkPhysicalDevice physical=VK_NULL_HANDLE;VkDevice device=VK_NULL_HANDLE;
    VkQueue queue=VK_NULL_HANDLE;VkDescriptorSetLayout layout=VK_NULL_HANDLE;VkPipelineLayout pl=VK_NULL_HANDLE;
    VkDescriptorPool pool=VK_NULL_HANDLE;VkCommandPool cp=VK_NULL_HANDLE;VkCommandBuffer cmd=VK_NULL_HANDLE;VkFence fence=VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties memory{};
    VkPhysicalDeviceProperties props{};
    bool recording=false,submitted=false;unsigned used=0;
    static void check(VkResult r){if(r!=VK_SUCCESS)throw std::runtime_error("Vulkan error "+std::to_string(int(r)));}
    void destroy(Buffer& b){if(b.p)vkUnmapMemory(device,b.m);if(b.b)vkDestroyBuffer(device,b.b,nullptr);if(b.m)vkFreeMemory(device,b.m,nullptr);b={};}
public:
    Compute()=default;Compute(const Compute&)=delete;Compute& operator=(const Compute&)=delete;
    ~Compute(){
        if(device){
            vkDeviceWaitIdle(device);for(auto& b:buffers)destroy(b);for(auto p:pipelines)if(p)vkDestroyPipeline(device,p,nullptr);
            if(fence)vkDestroyFence(device,fence,nullptr);
            if(cp)vkDestroyCommandPool(device,cp,nullptr);
            if(pool)vkDestroyDescriptorPool(device,pool,nullptr);
            if(pl)vkDestroyPipelineLayout(device,pl,nullptr);
            if(layout)vkDestroyDescriptorSetLayout(device,layout,nullptr);
            vkDestroyDevice(device,nullptr);
        }
        if(instance)vkDestroyInstance(instance,nullptr);
    }
    void init(bool software=false){
        if(device)return;
        VkApplicationInfo app{};app.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO;app.pApplicationName="AzeezOS native compute";app.apiVersion=VK_API_VERSION_1_1;
        VkInstanceCreateInfo ii{};ii.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;ii.pApplicationInfo=&app;check(vkCreateInstance(&ii,nullptr,&instance));
        uint32_t n=0;check(vkEnumeratePhysicalDevices(instance,&n,nullptr));std::vector<VkPhysicalDevice> ds(n);check(vkEnumeratePhysicalDevices(instance,&n,ds.data()));
        uint32_t family=0;
        for(auto d:ds){
            VkPhysicalDeviceProperties p{};vkGetPhysicalDeviceProperties(d,&p);
            if(!software&&(p.vendorID!=0x13b5||p.deviceType==VK_PHYSICAL_DEVICE_TYPE_CPU))continue;
            if(p.limits.maxPerStageDescriptorStorageBuffers<8||p.limits.maxDescriptorSetStorageBuffers<8)continue;
            uint32_t count=0;vkGetPhysicalDeviceQueueFamilyProperties(d,&count,nullptr);std::vector<VkQueueFamilyProperties> q(count);vkGetPhysicalDeviceQueueFamilyProperties(d,&count,q.data());
            for(uint32_t i=0;i<count;i++)if(q[i].queueCount&&(q[i].queueFlags&VK_QUEUE_COMPUTE_BIT)){physical=d;family=i;props=p;break;}
            if(physical)break;
        }
        if(!physical)throw std::runtime_error("No eligible Vulkan compute device");
        std::fprintf(stderr,"[az-vulkan] native compute on %s\n",props.deviceName);
        vkGetPhysicalDeviceMemoryProperties(physical,&memory);
        float priority=1;VkDeviceQueueCreateInfo qi{};qi.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;qi.queueFamilyIndex=family;qi.queueCount=1;qi.pQueuePriorities=&priority;
        VkDeviceCreateInfo di{};di.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;di.queueCreateInfoCount=1;di.pQueueCreateInfos=&qi;check(vkCreateDevice(physical,&di,nullptr,&device));vkGetDeviceQueue(device,family,0,&queue);
        std::array<VkDescriptorSetLayoutBinding,slots> lb{};
        for(unsigned i=0;i<slots;i++){lb[i].binding=i;lb[i].descriptorType=i==8?VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;lb[i].descriptorCount=1;lb[i].stageFlags=VK_SHADER_STAGE_COMPUTE_BIT;}
        VkDescriptorSetLayoutCreateInfo li{};li.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;li.bindingCount=slots;li.pBindings=lb.data();check(vkCreateDescriptorSetLayout(device,&li,nullptr,&layout));
        VkPushConstantRange push{};push.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT;push.size=16;
        VkPipelineLayoutCreateInfo pli{};pli.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;pli.setLayoutCount=1;pli.pSetLayouts=&layout;pli.pushConstantRangeCount=1;pli.pPushConstantRanges=&push;check(vkCreatePipelineLayout(device,&pli,nullptr,&pl));
        VkDescriptorPoolSize ps[]={{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,8*maxSets},{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,maxSets}};
        VkDescriptorPoolCreateInfo pi{};pi.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;pi.maxSets=maxSets;pi.poolSizeCount=2;pi.pPoolSizes=ps;check(vkCreateDescriptorPool(device,&pi,nullptr,&pool));
        VkCommandPoolCreateInfo ci{};ci.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;ci.queueFamilyIndex=family;ci.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;check(vkCreateCommandPool(device,&ci,nullptr,&cp));
        VkCommandBufferAllocateInfo ai{};ai.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;ai.commandPool=cp;ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;ai.commandBufferCount=1;check(vkAllocateCommandBuffers(device,&ai,&cmd));
        VkFenceCreateInfo fi{};fi.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;check(vkCreateFence(device,&fi,nullptr,&fence));
        upload(15,16,nullptr);bindings.fill(15);
    }
    void begin(){
        if(recording||submitted)throw std::runtime_error("Unconsumed compute command");
        check(vkResetDescriptorPool(device,pool,0));check(vkResetCommandBuffer(cmd,0));used=0;bindings.fill(15);
        VkCommandBufferBeginInfo bi{};bi.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;check(vkBeginCommandBuffer(cmd,&bi));recording=true;
    }
    void upload(unsigned index,size_t n,const void* p){
        if(index>=buffers.size()||submitted)throw std::runtime_error("Compute buffer state");
        const size_t original=n;n=std::max<size_t>(n,16);auto& b=buffers[index];
        if(n>b.n){
            if(n>props.limits.maxStorageBufferRange)throw std::runtime_error("Compute buffer limit");
            destroy(b);VkBufferCreateInfo ci{};ci.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;ci.size=n;ci.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;check(vkCreateBuffer(device,&ci,nullptr,&b.b));
            VkMemoryRequirements req{};vkGetBufferMemoryRequirements(device,b.b,&req);uint32_t type=UINT32_MAX;
            for(uint32_t i=0;i<memory.memoryTypeCount;i++)if((req.memoryTypeBits&(1u<<i))&&(memory.memoryTypes[i].propertyFlags&(VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))==(VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)){type=i;break;}
            if(type==UINT32_MAX)throw std::runtime_error("No coherent Vulkan memory");
            VkMemoryAllocateInfo ai{};ai.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;ai.allocationSize=req.size;ai.memoryTypeIndex=type;check(vkAllocateMemory(device,&ai,nullptr,&b.m));check(vkBindBufferMemory(device,b.b,b.m,0));check(vkMapMemory(device,b.m,0,n,0,&b.p));b.n=n;
        }
        // All callers pass at least 16 bytes when non-null except potential tiny data.
        if(p)std::memcpy(b.p,p,original);else if(index==15)std::memset(b.p,0,n);
    }
    void bind(unsigned index,unsigned slot){bindings.at(slot)=index;}
    void dispatch(unsigned index,const uint32_t* words,size_t bytes,unsigned x,unsigned y,unsigned z,const std::array<uint32_t,4>& push){
        if(!recording||used++>=maxSets||index>=pipelines.size())throw std::runtime_error("Dispatch budget");
        if(x>props.limits.maxComputeWorkGroupCount[0]||y>props.limits.maxComputeWorkGroupCount[1]||z>props.limits.maxComputeWorkGroupCount[2])throw std::runtime_error("Dispatch dimensions");
        auto& pipeline=pipelines[index];
        if(!pipeline){
            VkShaderModuleCreateInfo si{};si.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;si.codeSize=bytes;si.pCode=words;VkShaderModule sm=VK_NULL_HANDLE;check(vkCreateShaderModule(device,&si,nullptr,&sm));
            VkComputePipelineCreateInfo ci{};ci.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;ci.layout=pl;ci.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;ci.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;ci.stage.module=sm;ci.stage.pName="main";auto r=vkCreateComputePipelines(device,VK_NULL_HANDLE,1,&ci,nullptr,&pipeline);vkDestroyShaderModule(device,sm,nullptr);check(r);
        }
        VkDescriptorSetAllocateInfo ai{};ai.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;ai.descriptorPool=pool;ai.descriptorSetCount=1;ai.pSetLayouts=&layout;VkDescriptorSet set;check(vkAllocateDescriptorSets(device,&ai,&set));
        std::array<VkDescriptorBufferInfo,slots> db{};std::array<VkWriteDescriptorSet,slots> wr{};
        for(unsigned i=0;i<slots;i++){auto& b=buffers.at(bindings[i]);if(!b.b)throw std::runtime_error("Unbound compute buffer");db[i]={b.b,0,b.n};wr[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;wr[i].dstSet=set;wr[i].dstBinding=i;wr[i].descriptorCount=1;wr[i].descriptorType=i==8?VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;wr[i].pBufferInfo=&db[i];}
        vkUpdateDescriptorSets(device,slots,wr.data(),0,nullptr);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pl,0,1,&set,0,nullptr);vkCmdPushConstants(cmd,pl,VK_SHADER_STAGE_COMPUTE_BIT,0,16,push.data());vkCmdDispatch(cmd,x,y,z);
        VkMemoryBarrier bar{};bar.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER;bar.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;bar.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&bar,0,nullptr,0,nullptr);
    }
    void submit(){
        VkMemoryBarrier b{};b.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER;b.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;b.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&b,0,nullptr,0,nullptr);
        check(vkEndCommandBuffer(cmd));recording=false;check(vkResetFences(device,1,&fence));VkSubmitInfo si{};si.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO;si.commandBufferCount=1;si.pCommandBuffers=&cmd;check(vkQueueSubmit(queue,1,&si,fence));submitted=true;
    }
    const void* finish(unsigned index,size_t bytes){
        if(!submitted||bytes>buffers.at(index).n)throw std::runtime_error("No submitted Vulkan frame");
        check(vkWaitForFences(device,1,&fence,VK_TRUE,10000000000ull));submitted=false;return buffers[index].p;
    }
};
}
