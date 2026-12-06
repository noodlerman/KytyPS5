// testcs3: like testcs2 but pipeline creation runs on a worker thread with a
// timeout, so driver hangs don't stall bisection scripts.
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

static const char* g_path;
static uint32_t g_pushbytes = 128, g_subgroup = 0;
static volatile LONG g_done = 0;
static int g_result = -999;

static DWORD WINAPI worker(LPVOID) {
    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "testcs", .apiVersion = VK_API_VERSION_1_3};
    VkInstanceCreateInfo ici = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
    VkInstance inst;
    if (vkCreateInstance(&ici, NULL, &inst) != VK_SUCCESS) { g_result = -100; goto out; }
    uint32_t np = 0;
    vkEnumeratePhysicalDevices(inst, &np, NULL);
    VkPhysicalDevice phys[8];
    vkEnumeratePhysicalDevices(inst, &np, phys);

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
    f11.storageBuffer16BitAccess = VK_TRUE;

    const char* en[] = {"VK_EXT_subgroup_size_control"};
    VkDeviceCreateInfo dci = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &feat2,
        .enabledExtensionCount = 1, .ppEnabledExtensionNames = en};
    VkDevice dev;
    if (vkCreateDevice(phys[0], &dci, NULL, &dev) != VK_SUCCESS) { g_result = -101; goto out; }

    VkDescriptorSetLayoutBinding b = {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1,
                                      VK_SHADER_STAGE_COMPUTE_BIT, NULL};
    VkDescriptorSetLayoutCreateInfo dlci = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = 1, .pBindings = &b};
    VkDescriptorSetLayout dsl;
    vkCreateDescriptorSetLayout(dev, &dlci, NULL, &dsl);

    VkPushConstantRange pcr = {VK_SHADER_STAGE_COMPUTE_BIT, 0, g_pushbytes};
    VkPipelineLayoutCreateInfo plci = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1, .pSetLayouts = &dsl,
        .pushConstantRangeCount = g_pushbytes ? 1 : 0, .pPushConstantRanges = &pcr};
    VkPipelineLayout pl;
    vkCreatePipelineLayout(dev, &plci, NULL, &pl);

    size_t n; uint32_t* code = load_spv(g_path, &n);
    VkShaderModuleCreateInfo mci = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = n * 4, .pCode = code};
    VkShaderModule mod;
    VkResult r;
    __try { r = vkCreateShaderModule(dev, &mci, NULL, &mod); }
    __except (EXCEPTION_EXECUTE_HANDLER) { r = VK_ERROR_UNKNOWN; }
    if (r != VK_SUCCESS) { g_result = -102; goto out; }

    VkPipelineShaderStageCreateInfo stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
        .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = mod, .pName = "main"};
    VkPipelineShaderStageRequiredSubgroupSizeCreateInfo ss =
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_REQUIRED_SUBGROUP_SIZE_CREATE_INFO, NULL, g_subgroup};
    if (g_subgroup) stage.pNext = &ss;

    VkComputePipelineCreateInfo ci = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
        .stage = stage, .layout = pl};
    VkPipeline pipe = VK_NULL_HANDLE;
    VkPipelineCache pc;
    VkPipelineCacheCreateInfo pci = {VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
    vkCreatePipelineCache(dev, &pci, NULL, &pc);
    __try { r = vkCreateComputePipelines(dev, pc, 1, &ci, NULL, &pipe); }
    __except (EXCEPTION_EXECUTE_HANDLER) { r = VK_ERROR_UNKNOWN; }
    g_result = (int)r;
out:
    InterlockedExchange(&g_done, 1);
    return 0;
}

int main(int argc, char** argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 2) { fprintf(stderr, "usage: testcs3 <spv> [pushbytes] [subgroup] [timeout_s]\n"); return 2; }
    g_path = argv[1];
    if (argc > 2) g_pushbytes = (uint32_t)strtoul(argv[2], NULL, 0);
    if (argc > 3) g_subgroup = (uint32_t)strtoul(argv[3], NULL, 0);
    int timeout_s = argc > 4 ? atoi(argv[4]) : 30;

    HANDLE th = CreateThread(NULL, 0, worker, NULL, 0, NULL);
    DWORD w = WaitForSingleObject(th, timeout_s * 1000);
    if (w == WAIT_TIMEOUT) { printf("pipeline -> TIMEOUT\n"); ExitProcess(2); }
    printf("pipeline -> %d\n", g_result);
    return g_result == VK_SUCCESS ? 0 : 1;
}
