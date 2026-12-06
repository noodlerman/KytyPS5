#include <vulkan/vulkan.h>
#include <stdio.h>
int main(){
    VkApplicationInfo app={VK_STRUCTURE_TYPE_APPLICATION_INFO,.pApplicationName="x",.apiVersion=VK_API_VERSION_1_3};
    VkInstanceCreateInfo ici={VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&app};
    VkInstance i; vkCreateInstance(&ici,0,&i);
    uint32_t n=0; vkEnumeratePhysicalDevices(i,&n,0); VkPhysicalDevice p[4];
    vkEnumeratePhysicalDevices(i,&n,p);
    VkFormat fs[]={VK_FORMAT_D16_UNORM_S8_UINT,VK_FORMAT_D24_UNORM_S8_UINT,VK_FORMAT_D32_SFLOAT_S8_UINT,VK_FORMAT_D16_UNORM,VK_FORMAT_D32_SFLOAT};
    const char* names[]={"D16S8","D24S8","D32S8","D16","D32F"};
    for(int k=0;k<5;k++){
        VkFormatProperties2 fp2={VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2};
        vkGetPhysicalDeviceFormatProperties2(p[0],fs[k],&fp2);
        VkFormatProperties3 fp3={VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_3};
        VkPhysicalDeviceProperties2 pd={VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,.pNext=&fp3};
        // potential features live in VkFormatProperties3? try formatProperties3 via pNext chain is per-format; use VkFormatProperties2 only
        printf("%-6s optimal=0x%llx linear=0x%llx buffer=0x%llx\n",names[k],
          (unsigned long long)fp2.formatProperties.optimalTilingFeatures,
          (unsigned long long)fp2.formatProperties.linearTilingFeatures,
          (unsigned long long)fp2.formatProperties.bufferFeatures);
        VkImageFormatProperties ip;
        VkResult r = vkGetPhysicalDeviceImageFormatProperties(p[0],fs[k],VK_IMAGE_TYPE_2D,VK_IMAGE_TILING_OPTIMAL,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT,0,&ip);
        printf("       imageprops=%d samples=0x%x\n",(int)r,ip.sampleCounts);
    }
    return 0;
}
