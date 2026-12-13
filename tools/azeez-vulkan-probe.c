/* AzeezOS actual Vulkan compute test. No software fallback on RG DS. */
#include <vulkan/vulkan.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "azeez-vulkan-spv.h"
#define CHECK(call) do { VkResult r=(call); if(r!=VK_SUCCESS){fprintf(stderr,"%s: VkResult %d\n",#call,r);goto done;} } while(0)
int main(int argc,char**argv){
    int allow_software=argc==2&&!strcmp(argv[1],"--allow-software"),rc=1;
    const uint32_t n=4096,bytes=n*4;
    VkInstance instance=VK_NULL_HANDLE;VkDevice device=VK_NULL_HANDLE;
    VkBuffer buffer=VK_NULL_HANDLE;VkDeviceMemory memory=VK_NULL_HANDLE;
    VkShaderModule shader=VK_NULL_HANDLE;VkDescriptorSetLayout layout=VK_NULL_HANDLE;
    VkPipelineLayout pipeline_layout=VK_NULL_HANDLE;VkPipeline pipeline=VK_NULL_HANDLE;
    VkDescriptorPool pool=VK_NULL_HANDLE;VkCommandPool cmdpool=VK_NULL_HANDLE;
    VkFence fence=VK_NULL_HANDLE;void*mapped=NULL;
    VkApplicationInfo app={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.pApplicationName="AzeezOS Vulkan compute probe",.apiVersion=VK_API_VERSION_1_1};
    VkInstanceCreateInfo ici={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&app};
    CHECK(vkCreateInstance(&ici,NULL,&instance));
    uint32_t count=0;CHECK(vkEnumeratePhysicalDevices(instance,&count,NULL));
    if(!count||count>64){fprintf(stderr,"No usable Vulkan devices (%u)\n",count);goto done;}
    VkPhysicalDevice devices[64],physical=VK_NULL_HANDLE;CHECK(vkEnumeratePhysicalDevices(instance,&count,devices));
    uint32_t family=UINT32_MAX;
    for(uint32_t i=0;i<count;i++){
        VkPhysicalDeviceDriverProperties drv={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
        VkPhysicalDeviceProperties2 p={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,.pNext=&drv};
        vkGetPhysicalDeviceProperties2(devices[i],&p);
        printf("GPU: %s, vendor=%04x, Vulkan %u.%u.%u, driver=%s\n",p.properties.deviceName,p.properties.vendorID,
            VK_API_VERSION_MAJOR(p.properties.apiVersion),VK_API_VERSION_MINOR(p.properties.apiVersion),VK_API_VERSION_PATCH(p.properties.apiVersion),drv.driverName);
        if(!allow_software&&(p.properties.vendorID!=0x13b5||p.properties.deviceType==VK_PHYSICAL_DEVICE_TYPE_CPU||drv.driverID!=VK_DRIVER_ID_MESA_PANVK))continue;
        uint32_t qcount=0;vkGetPhysicalDeviceQueueFamilyProperties(devices[i],&qcount,NULL);
        if(qcount>64)continue;
        VkQueueFamilyProperties q[64];vkGetPhysicalDeviceQueueFamilyProperties(devices[i],&qcount,q);
        for(uint32_t j=0;j<qcount;j++)if(q[j].queueCount&&(q[j].queueFlags&VK_QUEUE_COMPUTE_BIT)){physical=devices[i];family=j;break;}
        if(physical)break;
    }
    if(!physical){fprintf(stderr,"No hardware PanVK compute queue; software renderer not accepted\n");goto done;}
    float priority=1.0f;
    VkDeviceQueueCreateInfo qi={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueFamilyIndex=family,.queueCount=1,.pQueuePriorities=&priority};
    VkDeviceCreateInfo di={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi};
    CHECK(vkCreateDevice(physical,&di,NULL,&device));
    VkQueue queue;vkGetDeviceQueue(device,family,0,&queue);
    VkBufferCreateInfo bi={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=bytes,.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,.sharingMode=VK_SHARING_MODE_EXCLUSIVE};
    CHECK(vkCreateBuffer(device,&bi,NULL,&buffer));
    VkMemoryRequirements req;vkGetBufferMemoryRequirements(device,buffer,&req);
    VkPhysicalDeviceMemoryProperties mp;vkGetPhysicalDeviceMemoryProperties(physical,&mp);
    uint32_t type=UINT32_MAX;
    for(uint32_t i=0;i<mp.memoryTypeCount;i++)if((req.memoryTypeBits&(1u<<i))&&
        (mp.memoryTypes[i].propertyFlags&(VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))==
         (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)){type=i;break;}
    if(type==UINT32_MAX){fprintf(stderr,"No coherent mapped buffer type\n");goto done;}
    VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=req.size,.memoryTypeIndex=type};
    CHECK(vkAllocateMemory(device,&ai,NULL,&memory));CHECK(vkBindBufferMemory(device,buffer,memory,0));
    CHECK(vkMapMemory(device,memory,0,bytes,0,&mapped));memset(mapped,0,bytes);
    VkShaderModuleCreateInfo si={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=sizeof(azeez_spv),.pCode=azeez_spv};
    CHECK(vkCreateShaderModule(device,&si,NULL,&shader));
    VkDescriptorSetLayoutBinding binding={.binding=0,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.descriptorCount=1,.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT};
    VkDescriptorSetLayoutCreateInfo li={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=1,.pBindings=&binding};
    CHECK(vkCreateDescriptorSetLayout(device,&li,NULL,&layout));
    VkPipelineLayoutCreateInfo pli={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&layout};
    CHECK(vkCreatePipelineLayout(device,&pli,NULL,&pipeline_layout));
    VkComputePipelineCreateInfo ci={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
        .stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=shader,.pName="main"},.layout=pipeline_layout};
    CHECK(vkCreateComputePipelines(device,VK_NULL_HANDLE,1,&ci,NULL,&pipeline));
    VkDescriptorPoolSize ps={.type=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.descriptorCount=1};
    VkDescriptorPoolCreateInfo pi={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=1,.pPoolSizes=&ps};
    CHECK(vkCreateDescriptorPool(device,&pi,NULL,&pool));
    VkDescriptorSet set;VkDescriptorSetAllocateInfo sai={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=pool,.descriptorSetCount=1,.pSetLayouts=&layout};
    CHECK(vkAllocateDescriptorSets(device,&sai,&set));
    VkDescriptorBufferInfo dbi={.buffer=buffer,.offset=0,.range=bytes};
    VkWriteDescriptorSet write={.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=set,.dstBinding=0,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.pBufferInfo=&dbi};
    vkUpdateDescriptorSets(device,1,&write,0,NULL);
    VkCommandPoolCreateInfo cpi={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.queueFamilyIndex=family};
    CHECK(vkCreateCommandPool(device,&cpi,NULL,&cmdpool));
    VkCommandBuffer cmd;VkCommandBufferAllocateInfo cai={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=cmdpool,.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY,.commandBufferCount=1};
    CHECK(vkAllocateCommandBuffers(device,&cai,&cmd));
    VkCommandBufferBeginInfo begin={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    CHECK(vkBeginCommandBuffer(cmd,&begin));vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
    vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline_layout,0,1,&set,0,NULL);vkCmdDispatch(cmd,n/64,1,1);
    VkMemoryBarrier barrier={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT,.dstAccessMask=VK_ACCESS_HOST_READ_BIT};
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&barrier,0,NULL,0,NULL);CHECK(vkEndCommandBuffer(cmd));
    VkFenceCreateInfo fi={.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};CHECK(vkCreateFence(device,&fi,NULL,&fence));
    VkSubmitInfo submit={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cmd};
    CHECK(vkQueueSubmit(queue,1,&submit,fence));CHECK(vkWaitForFences(device,1,&fence,VK_TRUE,10000000000ULL));
    uint32_t bad=0;for(uint32_t i=0;i<n;i++)if(((uint32_t*)mapped)[i]!=((i*1664525u+1013904223u)^0xa5a5a5a5u))bad++;
    printf("Vulkan compute: %u/%u exact matches (%s)\n",n-bad,n,allow_software?"CI, software permitted":"hardware PanVK required");rc=bad?1:0;
done:
    if(device){vkDeviceWaitIdle(device);if(mapped)vkUnmapMemory(device,memory);
        if(fence)vkDestroyFence(device,fence,NULL);if(cmdpool)vkDestroyCommandPool(device,cmdpool,NULL);
        if(pool)vkDestroyDescriptorPool(device,pool,NULL);if(pipeline)vkDestroyPipeline(device,pipeline,NULL);
        if(pipeline_layout)vkDestroyPipelineLayout(device,pipeline_layout,NULL);if(layout)vkDestroyDescriptorSetLayout(device,layout,NULL);
        if(shader)vkDestroyShaderModule(device,shader,NULL);if(buffer)vkDestroyBuffer(device,buffer,NULL);
        if(memory)vkFreeMemory(device,memory,NULL);vkDestroyDevice(device,NULL);}
    if(instance)vkDestroyInstance(instance,NULL);return rc;
}
