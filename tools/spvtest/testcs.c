// Minimal compute-pipeline repro: testcs <spv> [--push128] [--subgroup N]
#include <windows.h>
#include <vulkan/vulkan.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t* load_spv(const char* path, size_t* words) {
    FILE* f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", path); exit(2); }
    fseek(f, 0, SEEK_END); long n = ftell(f) / 4; fseek(f, 0, SEEK_SET);
    uint32_t* out = malloc(n * 4);
    if (fread(out, 4, n, f) != (size_t)n) { fprintf(stderr, "read fail\n"); exit(2); }
    fclose(f); *words = n; return out;
}

int main(int argc, char** argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 2) { fprintf(stderr, "usage: testcs <spv> [pushbytes] [subgroup]\n"); return 2; }
    const char* path = argv[1];
    uint32_t pushbytes = argc > 2 ? (uint32_t)strtoul(argv[2], NULL, 0) : 128;
    uint32_t subgroup = argc > 3 ? (uint32_t)strtoul(argv[3], NULL, 0) : 0;

    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "testcs", .apiVersion = VK_API_VERSION_1_3};
    VkInstanceCreateInfo ici = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
    VkInstance inst;
    if (vkCreateInstance(&ici, NULL, &inst) != VK_SUCCESS) { fprintf(stderr, "no instance\n"); return 1; }
    uint32_t np = 0;
    vkEnumeratePhysicalDevices(inst, &np, NULL);
    VkPhysicalDevice phys[8];
    vkEnumeratePhysicalDevices(inst, &np, phys);
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(phys[0], &props);
    printf("device: %s\n", props.deviceName);

    VkPhysicalDeviceVulkan11Features f11 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES};
    VkPhysicalDeviceVulkan12Features f12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    VkPhysicalDeviceSubgroupSizeControlFeatures sub =
        {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_FEATURES};
    VkPhysicalDeviceFeatures2 feat2 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &f11};
    f11.pNext = &f12; f12.pNext = &f13; f13.pNext = &sub;
    vkGetPhysicalDeviceFeatures2(phys[0], &feat2);
    sub.subgroupSizeControl = VK_TRUE;
    f12.shaderFloat16 = VK_TRUE;
    f12.shaderInt8 = VK_TRUE;
    f11.storageBuffer16BitAccess = VK_TRUE;

    const char* want[] = {
        "VK_KHR_shader_float_controls",
        "VK_EXT_subgroup_size_control",
        "VK_KHR_16bit_storage",
        "VK_KHR_8bit_storage",
        "VK_KHR_push_descriptor",
        "VK_KHR_shader_float16_int8",
        "VK_KHR_descriptor_update_template",
        "VK_EXT_shader_atomic_float",
        "VK_EXT_shader_atomic_float2",
        "VK_KHR_shader_clock",
        "VK_KHR_shader_maximal_reconvergence",
        "VK_KHR_index_type_uint8",
        "VK_EXT_shader_module_identifier",
        "VK_EXT_shader_leaf",
    };
    uint32_t ne = 0;
    vkEnumerateDeviceExtensionProperties(phys[0], NULL, &ne, NULL);
    VkExtensionProperties* ep = malloc(ne * sizeof(*ep));
    vkEnumerateDeviceExtensionProperties(phys[0], NULL, &ne, ep);
    const char* en[32] = {}; uint32_t next_ = 0;
    for (uint32_t i = 0; i < sizeof(want)/sizeof(want[0]); i++)
        for (uint32_t j = 0; j < ne; j++)
            if (!strcmp(ep[j].extensionName, want[i])) { en[next_++] = want[i]; break; }
    free(ep);
    VkDeviceCreateInfo dci = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &feat2,
        .enabledExtensionCount = next_, .ppEnabledExtensionNames = en};
    VkDevice dev;
    VkResult dr = vkCreateDevice(phys[0], &dci, NULL, &dev);
    printf("device create -> %d (exts %u)\n", (int)dr, next_);
    if (dr != VK_SUCCESS) return 1;

    // descriptor set layout: binding 0 = STORAGE_BUFFER x1, stage compute
    VkDescriptorSetLayoutBinding b = {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1,
                                      VK_SHADER_STAGE_COMPUTE_BIT, NULL};
    VkDescriptorSetLayoutCreateInfo dlci = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = 1, .pBindings = &b};
    VkDescriptorSetLayout dsl;
    VkResult r = vkCreateDescriptorSetLayout(dev, &dlci, NULL, &dsl);
    printf("dsl -> %d\n", (int)r);

    VkPushConstantRange pcr = {VK_SHADER_STAGE_COMPUTE_BIT, 0, pushbytes};
    VkPipelineLayoutCreateInfo plci = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1, .pSetLayouts = &dsl,
        .pushConstantRangeCount = pushbytes ? 1 : 0, .pPushConstantRanges = &pcr};
    VkPipelineLayout pl;
    r = vkCreatePipelineLayout(dev, &plci, NULL, &pl);
    printf("layout -> %d\n", (int)r);

    size_t n; uint32_t* code = load_spv(path, &n);
    printf("words=%zu creating module...\n", n);
    VkShaderModuleCreateInfo mci = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = n * 4, .pCode = code};
    VkShaderModule mod;
    __try { r = vkCreateShaderModule(dev, &mci, NULL, &mod); }
    __except (EXCEPTION_EXECUTE_HANDLER) { printf("module SEH fault\n"); r = VK_ERROR_UNKNOWN; }
    printf("module -> %d\n", (int)r);
    if (r != VK_SUCCESS) return 1;

    VkPipelineShaderStageCreateInfo stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
        .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = mod, .pName = "main"};
    VkPipelineShaderStageRequiredSubgroupSizeCreateInfo ss =
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_REQUIRED_SUBGROUP_SIZE_CREATE_INFO, NULL, subgroup};
    if (subgroup) stage.pNext = &ss;

    VkComputePipelineCreateInfo ci = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
        .stage = stage, .layout = pl};
    VkPipeline pipe = VK_NULL_HANDLE;
    VkPipelineCacheCreateInfo pci = {VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
    VkPipelineCache pc;
    vkCreatePipelineCache(dev, &pci, NULL, &pc);
    ci.flags = VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT;
    __try { r = vkCreateComputePipelines(dev, pc, 1, &ci, NULL, &pipe); }
    __except (EXCEPTION_EXECUTE_HANDLER) { printf("pipeline SEH fault\n"); r = VK_ERROR_UNKNOWN; }
    printf("pipeline -> %d (%s)\n", (int)r, r == VK_SUCCESS ? "OK" : "FAIL");
    return r == VK_SUCCESS ? 0 : 1;
}
