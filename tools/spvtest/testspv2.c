// Minimal Vulkan pipeline-creation repro for KytyPS5-GTA failing shaders (C API).
// Usage: testspv2 <mode> [spvdir]
//   realA / realB / realAll : exact pipefail-state replay
#include <windows.h>
#include <vulkan/vulkan.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint32_t sel, bind; VkDescriptorType type; uint32_t count; } Bind;
// sel: 1=vertex-stage binding, 2=fragment-stage binding

static VkPipelineCache g_pc;
static int g_prov_last = 0;
static int g_topo = -1;
static int g_topo_strip = 1, g_pnext = 1, g_dyn = 1, g_pushflag = 1, g_allstage = 0;
static int g_nodepth = 0, g_nodepthclamp = 0, g_onecolor = 0;
static int g_seh_hit = 0;

static uint32_t* load_spv(const char* path, size_t* words) {
    FILE* f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", path); exit(2); }
    fseek(f, 0, SEEK_END); long n = ftell(f) / 4; fseek(f, 0, SEEK_SET);
    uint32_t* out = malloc(n * 4);
    if (fread(out, 4, n, f) != (size_t)n) { fprintf(stderr, "read fail\n"); exit(2); }
    fclose(f); *words = n; return out;
}

static VkDescriptorSetLayout make_dsl(VkDevice dev, const Bind* bs, uint32_t n) {
    VkDescriptorSetLayoutBinding* v = calloc(n, sizeof(*v));
    for (uint32_t i = 0; i < n; i++) {
        v[i].binding = bs[i].bind;
        v[i].descriptorType = bs[i].type;
        v[i].descriptorCount = bs[i].count;
        v[i].stageFlags = g_allstage ? VK_SHADER_STAGE_ALL
                         : bs[i].sel == 1 ? VK_SHADER_STAGE_VERTEX_BIT
                         : bs[i].sel == 2 ? VK_SHADER_STAGE_FRAGMENT_BIT
                         : VK_SHADER_STAGE_ALL;
    }
    VkDescriptorSetLayoutCreateInfo ci = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
                .flags = g_pushflag ? VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR : 0,
        .bindingCount = n, .pBindings = v};
    VkDescriptorSetLayout l = VK_NULL_HANDLE;
    VkResult r = vkCreateDescriptorSetLayout(dev, &ci, NULL, &l);
    if (r != VK_SUCCESS) { fprintf(stderr, "dsl failed %d\n", r); exit(3); }
    free(v); return l;
}

static VkShaderModule mkmod(VkDevice dev, const char* path) {
    size_t n; uint32_t* code = load_spv(path, &n);
    printf("module %-46s words=%zu creating...\n", path, n);
    VkShaderModuleCreateInfo mci = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    mci.codeSize = n * 4; mci.pCode = code;
    VkShaderModule m = VK_NULL_HANDLE;
    VkResult r;
#ifdef _WIN32
    __try { r = vkCreateShaderModule(dev, &mci, NULL, &m); }
    __except (EXCEPTION_EXECUTE_HANDLER) { printf("module SEH-fault"); fputc(10, stdout); r = VK_ERROR_UNKNOWN; }
#else
    r = vkCreateShaderModule(dev, &mci, NULL, &m);
#endif
    printf("module %-46s -> %d\n", path, (int)r);
    free(code); return m;
}

static VkResult test_real(const char* name, VkDevice dev, const char* vs_path, const char* ps_path,
                      const Bind* bs, uint32_t nbind,
                      int ncolors, const VkFormat* cfs, VkFormat df, VkFormat sf) {
    printf("%-8s dsl...\n", name);
    VkShaderModule vs = vs_path ? mkmod(dev, vs_path) : VK_NULL_HANDLE;
    VkShaderModule ps = ps_path ? mkmod(dev, ps_path) : VK_NULL_HANDLE;
    VkDescriptorSetLayout dsl = make_dsl(dev, bs, nbind);
    VkPushConstantRange pcr = {VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 128};
    VkPipelineLayoutCreateInfo pci = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pci.setLayoutCount = 1; pci.pSetLayouts = &dsl;
    pci.pushConstantRangeCount = 1; pci.pPushConstantRanges = &pcr;
    VkPipelineLayout pl = VK_NULL_HANDLE;
    vkCreatePipelineLayout(dev, &pci, NULL, &pl);

    VkPipelineShaderStageCreateInfo stages[2] = {};
    uint32_t n = 0;
    if (vs) { stages[n].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
              stages[n].stage = VK_SHADER_STAGE_VERTEX_BIT; stages[n].module = vs; stages[n].pName = "main"; n++; }
    if (ps) { stages[n].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
              stages[n].stage = VK_SHADER_STAGE_FRAGMENT_BIT; stages[n].module = ps; stages[n].pName = "main"; n++; }
    VkPipelineVertexInputStateCreateInfo vi = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = g_topo >= 0 ? (VkPrimitiveTopology)g_topo : (g_topo_strip ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST)};
    VkViewport vw = {0, 0, 1, 1, 0, 1};
    VkRect2D sc = {{0, 0}, {1, 1}};
    VkPipelineViewportDepthClipControlCreateInfoEXT dcc =
        {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_DEPTH_CLIP_CONTROL_CREATE_INFO_EXT, NULL, VK_FALSE};
    VkPipelineViewportStateCreateInfo vp = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .pNext = g_pnext ? &dcc : NULL, .viewportCount = 1, .pViewports = &vw, .scissorCount = 1, .pScissors = &sc};
    VkPipelineRasterizationProvokingVertexStateCreateInfoEXT pvs =
        {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_PROVOKING_VERTEX_STATE_CREATE_INFO_EXT, NULL,
         g_prov_last ? VK_PROVOKING_VERTEX_MODE_LAST_VERTEX_EXT : VK_PROVOKING_VERTEX_MODE_FIRST_VERTEX_EXT};
    VkPipelineRasterizationDepthClipStateCreateInfoEXT rdc =
        {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_DEPTH_CLIP_STATE_CREATE_INFO_EXT, &pvs, VK_TRUE};
    VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .pNext = g_pnext ? &rdc : NULL, .polygonMode = VK_POLYGON_MODE_FILL, .cullMode = VK_CULL_MODE_NONE,
        .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE, .lineWidth = 1.0f,
        .depthClampEnable = g_nodepthclamp ? VK_FALSE : VK_TRUE};
    VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT};
    VkPipelineDepthStencilStateCreateInfo ds = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkPipelineColorBlendAttachmentState cba[4] = {};
    for (int i = 0; i < 4; i++)
        cba[i].colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                               VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cb = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
                .attachmentCount = g_onecolor && ncolors > 1 ? 1 : ncolors, .pAttachments = cba};
    VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
                .colorAttachmentCount = g_onecolor && ncolors > 1 ? 1 : ncolors,
        .pColorAttachmentFormats = cfs,
                .depthAttachmentFormat = g_nodepth ? VK_FORMAT_UNDEFINED : df,
        .stencilAttachmentFormat = g_nodepth ? VK_FORMAT_UNDEFINED : sf};
    VkDynamicState dyn[18] = {
        VK_DYNAMIC_STATE_VIEWPORT_WITH_COUNT, VK_DYNAMIC_STATE_SCISSOR_WITH_COUNT,
        VK_DYNAMIC_STATE_LINE_WIDTH, VK_DYNAMIC_STATE_CULL_MODE, VK_DYNAMIC_STATE_FRONT_FACE,
        VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE, VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE,
        VK_DYNAMIC_STATE_DEPTH_COMPARE_OP, VK_DYNAMIC_STATE_DEPTH_BIAS_ENABLE,
        VK_DYNAMIC_STATE_DEPTH_BIAS, VK_DYNAMIC_STATE_STENCIL_TEST_ENABLE,
        VK_DYNAMIC_STATE_STENCIL_OP, VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK,
        VK_DYNAMIC_STATE_STENCIL_REFERENCE, VK_DYNAMIC_STATE_STENCIL_WRITE_MASK,
        VK_DYNAMIC_STATE_BLEND_CONSTANTS, VK_DYNAMIC_STATE_DEPTH_BOUNDS_TEST_ENABLE,
        VK_DYNAMIC_STATE_DEPTH_BOUNDS};
    VkPipelineDynamicStateCreateInfo dsi = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
                .dynamicStateCount = g_dyn ? 18 : 0, .pDynamicStates = g_dyn ? dyn : NULL};
    VkGraphicsPipelineCreateInfo pi = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .flags = getenv("PSX_NOOPT") ? VK_PIPELINE_CREATE_DISABLE_OPTIMIZATION_BIT : 0,
        .pNext = &ri, .stageCount = n, .pStages = stages,
        .pVertexInputState = &vi, .pInputAssemblyState = &ia,
        .pViewportState = &vp, .pRasterizationState = &rs,
        .pMultisampleState = &ms, .pDepthStencilState = &ds,
                .pColorBlendState = &cb, .pDynamicState = &dsi, .layout = pl};
    printf("%-8s creating...\n", name);
    VkPipeline pipe = VK_NULL_HANDLE;
    VkResult r;
#ifdef _WIN32
    fprintf(stderr, "flags=0x%x", (unsigned)pi.flags); fputc(10, stderr);
    __try {
        r = vkCreateGraphicsPipelines(dev, g_pc, 1, &pi, NULL, &pipe);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_seh_hit = 1;
        r = VK_ERROR_UNKNOWN;
    }
#else
    r = vkCreateGraphicsPipelines(dev, g_pc, 1, &pi, NULL, &pipe);
#endif
    printf("%-8s -> %d\n", name, (int)r);
    if (vs) vkDestroyShaderModule(dev, vs, NULL);
    if (ps) vkDestroyShaderModule(dev, ps, NULL);
    return r;
}

// rect_list pipeline replay: VS + generated TCS/TES + PS, patch list, pcp=3,
// 2 color formats + D16S8 depth (the pipefail_6f9e9782 state).
static int g_skip_ps, g_skip_tess, g_triv_vs;
static const char* g_rect_ps;
static void test_rect(const char* name, VkDevice dev, const char* dir) {
    char p[512];
    snprintf(p, 512, "%s/%s", dir, g_triv_vs ? "trivial.vert.spv" : "fail_VS_6f9e978243267b71.spv");
    VkShaderModule vs = mkmod(dev, p);
    VkShaderModule tcs = VK_NULL_HANDLE, tes = VK_NULL_HANDLE, ps = VK_NULL_HANDLE;
    if (!g_skip_tess) {
        snprintf(p, 512, "%s/_tcs_dump.spv", dir);
        tcs = mkmod(dev, p);
        snprintf(p, 512, "%s/_tes_dump.spv", dir);
        tes = mkmod(dev, p);
    }
    if (!g_skip_ps) {
        snprintf(p, 512, "%s/%s", dir, g_rect_ps ? g_rect_ps : "fail_PS_35062359573ec117.spv");
        ps = mkmod(dev, p);
    }

    Bind rb[] = {
        {1,3,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,1}, {1,10,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,2},
        {1,55,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1},
        {2,60,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,11}, {2,61,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,1},
        {2,63,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,65564}, {2,64,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,65538},
        {2,70,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,5}, {2,74,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,1},
        {2,111,VK_DESCRIPTOR_TYPE_SAMPLER,6},
        {2,113,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1}, {2,114,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1},
        {2,115,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1}, {2,116,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1},
        {2,119,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1}};
    VkDescriptorSetLayout dsl = make_dsl(dev, rb, 15);
    VkPushConstantRange pcr = {VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 128};
    VkPipelineLayoutCreateInfo pci = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pci.setLayoutCount = 1; pci.pSetLayouts = &dsl;
    pci.pushConstantRangeCount = 1; pci.pPushConstantRanges = &pcr;
    VkPipelineLayout pl = VK_NULL_HANDLE;
    vkCreatePipelineLayout(dev, &pci, NULL, &pl);

    VkPipelineShaderStageCreateInfo st[4] = {};
    uint32_t nst = 0;
    st[nst].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    st[nst].stage = VK_SHADER_STAGE_VERTEX_BIT; st[nst].module = vs; st[nst].pName = "main"; nst++;
    if (!g_skip_tess) {
        st[nst].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        st[nst].stage = VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT; st[nst].module = tcs; st[nst].pName = "main"; nst++;
        st[nst].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        st[nst].stage = VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT; st[nst].module = tes; st[nst].pName = "main"; nst++;
    }
    if (!g_skip_ps) {
        st[nst].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        st[nst].stage = VK_SHADER_STAGE_FRAGMENT_BIT; st[nst].module = ps; st[nst].pName = "main"; nst++;
    }

    VkPipelineVertexInputStateCreateInfo vi = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = g_skip_tess ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST : VK_PRIMITIVE_TOPOLOGY_PATCH_LIST};
    VkPipelineTessellationStateCreateInfo ts = {VK_STRUCTURE_TYPE_PIPELINE_TESSELLATION_STATE_CREATE_INFO,
        .patchControlPoints = 3};
    VkViewport vw = {0, 0, 1, 1, 0, 1};
    VkRect2D sc = {{0, 0}, {1, 1}};
    VkPipelineViewportDepthClipControlCreateInfoEXT dcc =
        {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_DEPTH_CLIP_CONTROL_CREATE_INFO_EXT, NULL, VK_FALSE};
    VkPipelineViewportStateCreateInfo vp = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .pNext = &dcc, .viewportCount = 1, .pViewports = &vw, .scissorCount = 1, .pScissors = &sc};
    VkPipelineRasterizationProvokingVertexStateCreateInfoEXT pvs =
        {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_PROVOKING_VERTEX_STATE_CREATE_INFO_EXT, NULL,
         VK_PROVOKING_VERTEX_MODE_FIRST_VERTEX_EXT};
    VkPipelineRasterizationDepthClipStateCreateInfoEXT rdc =
        {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_DEPTH_CLIP_STATE_CREATE_INFO_EXT, &pvs, VK_TRUE};
    VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .pNext = &rdc, .polygonMode = VK_POLYGON_MODE_FILL, .cullMode = VK_CULL_MODE_NONE,
        .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE, .lineWidth = 1.0f, .depthClampEnable = VK_TRUE};
    VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT};
    VkPipelineDepthStencilStateCreateInfo ds = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkPipelineColorBlendAttachmentState cba[2] = {};
    for (int i = 0; i < 2; i++)
        cba[i].colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                               VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cb = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 2, .pAttachments = cba};
    VkFormat cfs[2] = {VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_R32_UINT};
    VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
        .colorAttachmentCount = 2, .pColorAttachmentFormats = cfs,
        .depthAttachmentFormat = VK_FORMAT_D16_UNORM_S8_UINT,
        .stencilAttachmentFormat = VK_FORMAT_D16_UNORM_S8_UINT};
    VkDynamicState dyn[18] = {
        VK_DYNAMIC_STATE_VIEWPORT_WITH_COUNT, VK_DYNAMIC_STATE_SCISSOR_WITH_COUNT,
        VK_DYNAMIC_STATE_LINE_WIDTH, VK_DYNAMIC_STATE_CULL_MODE, VK_DYNAMIC_STATE_FRONT_FACE,
        VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE, VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE,
        VK_DYNAMIC_STATE_DEPTH_COMPARE_OP, VK_DYNAMIC_STATE_DEPTH_BIAS_ENABLE,
        VK_DYNAMIC_STATE_DEPTH_BIAS, VK_DYNAMIC_STATE_STENCIL_TEST_ENABLE,
        VK_DYNAMIC_STATE_STENCIL_OP, VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK,
        VK_DYNAMIC_STATE_STENCIL_REFERENCE, VK_DYNAMIC_STATE_STENCIL_WRITE_MASK,
        VK_DYNAMIC_STATE_BLEND_CONSTANTS, VK_DYNAMIC_STATE_DEPTH_BOUNDS_TEST_ENABLE,
        VK_DYNAMIC_STATE_DEPTH_BOUNDS};
    VkPipelineDynamicStateCreateInfo dsi = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = 18, .pDynamicStates = dyn};
    VkGraphicsPipelineCreateInfo pi = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .pNext = &ri, .stageCount = nst, .pStages = st,
        .pVertexInputState = &vi, .pInputAssemblyState = &ia,
        .pTessellationState = g_skip_tess ? NULL : &ts, .pViewportState = &vp, .pRasterizationState = &rs,
        .pMultisampleState = &ms, .pDepthStencilState = &ds,
        .pColorBlendState = &cb, .pDynamicState = &dsi, .layout = pl};
    printf("%-8s creating...\n", name);
    VkPipeline pipe = VK_NULL_HANDLE;
    VkResult r = vkCreateGraphicsPipelines(dev, g_pc, 1, &pi, NULL, &pipe);
    printf("%-8s -> %d\n", name, (int)r);
    if (vs) vkDestroyShaderModule(dev, vs, NULL);
    if (tcs) vkDestroyShaderModule(dev, tcs, NULL);
    if (tes) vkDestroyShaderModule(dev, tes, NULL);
    if (ps) vkDestroyShaderModule(dev, ps, NULL);
}


static VkDevice g_race_dev;
static const char* g_race_vs;
static const char* g_race_ps;
static const Bind* g_race_b;
static uint32_t g_race_nb;
static DWORD WINAPI race_proc(LPVOID) {
    test_real("race", g_race_dev, g_race_vs, g_race_ps, g_race_b, g_race_nb, 2, (VkFormat[]){VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8_UNORM},
              VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT);
    return 0;
}
static int parse_binds(const char* path, Bind* fb, uint32_t cap) {
    FILE* bf = fopen(path, "r");
    if (!bf) return -1;
    char ln[128]; uint32_t nb = 0;
    while (fgets(ln, sizeof ln, bf) && nb < cap) {
        unsigned sel, bind, cnt; char ty[64];
        if (sscanf(ln, "%u %u %63s %u", &sel, &bind, ty, &cnt) != 4) continue;
        VkDescriptorType t = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        if (!strcmp(ty, "STORAGE_BUFFER")) t = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        else if (!strcmp(ty, "SAMPLER")) t = VK_DESCRIPTOR_TYPE_SAMPLER;
        else if (!strcmp(ty, "STORAGE_IMAGE")) t = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        else if (!strcmp(ty, "UNIFORM_BUFFER")) t = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        else if (!strcmp(ty, "COMBINED_IMAGE_SAMPLER")) t = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        fb[nb].sel = sel; fb[nb].bind = bind; fb[nb].type = t; fb[nb].count = cnt; nb++;
    }
    fclose(bf); return (int)nb;
}

static DWORD WINAPI loop_proc(LPVOID p) {
    VkDevice dev = (VkDevice)p;
    static Bind fb[64];
    // binds parsed by caller into fb via global
    extern int g_loop_nb; extern Bind g_loop_b[64];
    for (int i = 0; i < 50; i++)
        test_real("loop", dev, "H:/repos/KytyPS5-GTA/_Build/windows/_Shaders/trivial.vert.spv",
                  getenv("LOOP_FRAG") ? getenv("LOOP_FRAG") : "H:/repos/KytyPS5-GTA/_Build/windows/_Shaders/fail_PS_35062359573ec117.spv",
                  g_loop_b, g_loop_nb, 2,
                  (VkFormat[]){VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8_UNORM},
                  VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT);
    return 0;
}
int g_loop_nb; Bind g_loop_b[64];
#ifdef _WIN32
static LONG WINAPI veh_log(EXCEPTION_POINTERS* ep) {
    fprintf(stderr, "VEH code=0x%lx addr=%p");
    fputc(10, stderr);
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif
int main(int argc, char** argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
#ifdef _WIN32
    AddVectoredExceptionHandler(1, veh_log);
#endif

    setvbuf(stdout, NULL, _IONBF, 0);
    const char* mode = argc > 1 ? argv[1] : "realA";
    const char* dir = argc > 2 ? argv[2] : ".";
    char vs8997[512], vs6a8[512], psad5[512], ps49[512];
    snprintf(vs8997, 512, "%s/fail_VS_8997d5df018eb429.spv", dir);
    snprintf(vs6a8, 512, "%s/fail_VS_6a8f451ad553b2e1.spv", dir);
    snprintf(psad5, 512, "%s/fail_PS_ad5039bf1558a79c.spv", dir);
    snprintf(ps49, 512, "%s/fail_PS_4945f0422d3a83d8.spv", dir);
    char tvs[512], tps[512];
    snprintf(tvs, 512, "%s/trivial.vert.spv", dir);
    snprintf(tps, 512, "%s/trivial.frag.spv", dir);

    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "spvtest", .apiVersion = VK_API_VERSION_1_3};
    VkInstanceCreateInfo ici = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
    VkInstance inst;
    if (vkCreateInstance(&ici, NULL, &inst) != VK_SUCCESS) { fprintf(stderr, "no instance\n"); return 1; }
    uint32_t np = 0;
    vkEnumeratePhysicalDevices(inst, &np, NULL);
    VkPhysicalDevice phys[4];
    vkEnumeratePhysicalDevices(inst, &np, phys);
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(phys[0], &props);
    printf("device: %s\n", props.deviceName);

    VkPhysicalDeviceVulkan11Features f11 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES};
    VkPhysicalDeviceVulkan12Features f12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    VkPhysicalDeviceFragmentShaderBarycentricFeaturesKHR bary =
        {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADER_BARYCENTRIC_FEATURES_KHR};
    VkPhysicalDeviceShaderSubgroupExtendedTypesFeaturesKHR ext_types =
        {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_SUBGROUP_EXTENDED_TYPES_FEATURES_KHR};
    VkPhysicalDeviceFeatures2 feat2 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &f11};
    f11.pNext = &f12; f12.pNext = &f13; f13.pNext = &bary;
    bary.pNext = &ext_types;
    vkGetPhysicalDeviceFeatures2(phys[0], &feat2);

    const char* want[] = {
        "VK_KHR_fragment_shader_barycentric",
        "VK_AMD_gpu_shader_half_float",
        "VK_AMD_shader_explicit_vertex_parameter",
        "VK_KHR_shader_subgroup_extended_types",
        "VK_EXT_depth_clip_control",
        "VK_EXT_depth_clip_enable",
        "VK_EXT_provoking_vertex",
        "VK_EXT_extended_dynamic_state",
        "VK_EXT_descriptor_indexing",
        "VK_KHR_maintenance5",
        "VK_KHR_maintenance6",
        "VK_KHR_shader_float16_int8",
        "VK_KHR_shader_float_controls",
        "VK_KHR_16bit_storage",
        "VK_KHR_8bit_storage",
        "VK_KHR_push_descriptor",
        "VK_KHR_dynamic_rendering",
        "VK_EXT_shader_atomic_float",
        "VK_EXT_shader_atomic_float2",
        "VK_KHR_maintenance7",
        "VK_KHR_maintenance8",
        "VK_EXT_index_type_uint8",
        "VK_EXT_mesh_shader",
        "VK_EXT_conservative_rasterization",
        "VK_EXT_fragment_shader_interlock",
        "VK_KHR_fragment_shading_rate",
        "VK_KHR_shader_clock",
        "VK_KHR_shader_maximal_reconvergence",
        "VK_EXT_shader_realtime_clock",
        "VK_EXT_shader_object",
        "VK_EXT_graphics_pipeline_library",
        "VK_EXT_pipeline_creation_cache_control",
        "VK_EXT_custom_border_color",
        "VK_EXT_border_color_swizzle",
        "VK_EXT_shader_stencil_export",
        "VK_EXT_shader_quad_control",
        "VK_EXT_shader_image_atomic_int64",
        "VK_EXT_shader_module_identifier",
        "VK_EXT_shader_leaf",
    };
    uint32_t next_ = 0; const char* en[64] = {};
    uint32_t ne = 0;
    vkEnumerateDeviceExtensionProperties(phys[0], NULL, &ne, NULL);
    VkExtensionProperties* ep = malloc(ne * sizeof(*ep));
    vkEnumerateDeviceExtensionProperties(phys[0], NULL, &ne, ep);
    for (uint32_t i = 0; i < 39; i++)
        for (uint32_t j = 0; j < ne; j++)
            if (!strcmp(ep[j].extensionName, want[i])) { en[next_++] = want[i]; break; }
    free(ep);
    VkDeviceCreateInfo dci = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &feat2,
        .enabledExtensionCount = next_, .ppEnabledExtensionNames = en};
    VkDevice dev;
    VkResult dr = vkCreateDevice(phys[0], &dci, NULL, &dev);
    printf("device create -> %d\n", (int)dr);
    if (dr != VK_SUCCESS) return 1;
    { VkPipelineCacheCreateInfo pci2 = {VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
      vkCreatePipelineCache(dev, &pci2, NULL, &g_pc); }

    // exact pipefail bindings (sel 1=VS stage, 2=PS stage)
    Bind rA[] = {{1,0,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,4},{1,3,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,1},
        {1,55,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1},
        {2,60,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1},{2,115,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1}};
    Bind rB[] = {{1,0,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,4},{1,3,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,1},
        {1,55,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1},
        {2,60,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,7},{2,63,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,3},
        {2,70,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,2},{2,115,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1}};
    VkFormat cfa[2] = {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8_UNORM};
    if (argc > 3 && strcmp(mode, "syn")) {
        unsigned t = (unsigned)strtoul(argv[3], NULL, 16);
        g_topo_strip = !(t & 1); g_pnext = !(t & 2); g_dyn = !(t & 4);
        g_pushflag = !(t & 8); g_allstage = !!(t & 0x10); g_nodepth = !!(t & 0x20);
        g_nodepthclamp = !!(t & 0x40); g_onecolor = !!(t & 0x80);
        printf("toggles topo=%d pnext=%d dyn=%d pushflag=%d allstage=%d nodepth=%d\n",
               g_topo_strip, g_pnext, g_dyn, g_pushflag, g_allstage, g_nodepth);
    }

    if (!strcmp(mode, "realA") || !strcmp(mode, "realAll"))
        test_real("realA", dev, vs8997, psad5, rA, 5, 0, cfa,
                  VK_FORMAT_D16_UNORM, VK_FORMAT_UNDEFINED);
    if (!strncmp(mode, "triv", 4)) {
        // trivial shaders, same state; arg2 selects attachment combo
        Bind tb = {{3,0,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1}};
        int nc = mode[4] == '0' ? 0 : mode[4] == '1' ? 1 : 2;
        test_real("triv", dev, tvs, tps, &tb, 1, nc, cfa,
                  VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT);
        return 0;
    }
    if (!strncmp(mode, "part", 4)) {
        // partAv / partAp / partBv / partBp : one failing stage + trivial counterpart
        int pairA = mode[4] == 'A';
        int isVS  = mode[5] == 'v';
        const char* vp = pairA ? vs8997 : vs6a8;
        const char* pp = pairA ? psad5 : ps49;
        const Bind* bb = pairA ? rA : rB;
        uint32_t nb = pairA ? 5 : 7;
        if (isVS) test_real("vsOnly", dev, vp, tps, bb, nb, 2, cfa,
                            VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT);
        else     test_real("psOnly", dev, tvs, pp, bb, nb, 2, cfa,
                           VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT);
        return 0;
    }
    if (!strcmp(mode, "syn")) {
        // trivVS + arbitrary frag (argv[3] file), strip+2colors+depth (the failing combo)
        char fp[512]; snprintf(fp, 512, "%s/%s", dir, argv[3]);
        g_topo_strip = 1; g_pnext = 1; g_dyn = 1; g_pushflag = 1; g_allstage = 0;
        g_nodepth = 0; g_nodepthclamp = 0; g_onecolor = 0;
        test_real("syn-att", dev, tvs, fp, rB, 7, 2, cfa,
                  VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT);
        g_nodepth = 1;
        test_real("syn-nd", dev, tvs, fp, rB, 7, 2, cfa, VK_FORMAT_UNDEFINED, VK_FORMAT_UNDEFINED);
        g_nodepth = 0; g_topo_strip = 0;
        test_real("syn-list", dev, tvs, fp, rB, 7, 2, cfa,
                  VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT);
        g_nodepth = 1; g_onecolor = 1;
        test_real("syn-nd1c", dev, tvs, fp, rB, 7, 1, cfa, VK_FORMAT_UNDEFINED, VK_FORMAT_UNDEFINED);
        // strip + 2 colors both R8G8B8A8 (is R8G8 the problem?)
        g_nodepth = 0; g_onecolor = 0; g_topo = -1; g_topo_strip = 1;
        VkFormat cfa2[2] = {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM};
        test_real("syn-2rgba", dev, tvs, fp, rB, 7, 2, cfa2,
                  VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT);
        // triangle fan + 2 colors + depth
        g_topo = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN;
        test_real("syn-fan", dev, tvs, fp, rB, 7, 2, cfa,
                  VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT);
        // line list + 2 colors + depth (non-tri topology)
        g_topo = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
        test_real("syn-lines", dev, tvs, fp, rB, 7, 2, cfa,
                  VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT);
        // patch list
        g_topo = VK_PRIMITIVE_TOPOLOGY_PATCH_LIST;
        test_real("syn-patch", dev, tvs, fp, rB, 7, 2, cfa,
                  VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT);
        // strip + 2 colors + depth, NO provoking-vertex/depthclip pNext chain
        g_topo = -1; g_pnext = 0;
        test_real("syn-nopv", dev, tvs, fp, rB, 7, 2, cfa,
                  VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT);
        // strip + 2 colors + depth, provoking LAST_VERTEX instead of FIRST
        g_pnext = 1; g_prov_last = 1;
        test_real("syn-lv", dev, tvs, fp, rB, 7, 2, cfa,
                  VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT);
        g_prov_last = 0; g_topo = -1; g_pnext = 1;
        return 0;
    }
    if (!strcmp(mode, "rectx")) {
        // rectx <dir> <psfile> [flags]: pipefail-state replay with a chosen pixel shader.
        if (argc > 3) g_rect_ps = argv[3];
        if (argc > 4) {
            for (const char* c = argv[4]; *c; c++) {
                if (*c == 'p') g_skip_ps = 1;
                if (*c == 't') g_skip_tess = 1;
                if (*c == 'v') g_triv_vs = 1;
            }
        }
        test_rect("rectx", dev, dir);
        return 0;
    }
    if (argc > 3) {
        for (const char* c = argv[3]; *c; c++) {
            if (*c == 'p') g_skip_ps = 1;
            if (*c == 't') g_skip_tess = 1;
            if (*c == 'v') g_triv_vs = 1;
        }
    }
    if (!strcmp(mode, "psx")) {
        // argv[2] = frag spv path; exit 0 iff pipeline creation fails (reduce interestingness)
        g_topo_strip = 1; g_pnext = 1; g_dyn = 1; g_pushflag = 1; g_allstage = 0;
        g_nodepth = 0; g_nodepthclamp = 0; g_onecolor = 0;
        { FILE* af = fopen("argvlog.txt", "a"); if (af) { for (int i = 0; i < argc; i++) fprintf(af, "argv[%d]=%s", i, argv[i]); fputc(10, af); fclose(af); } }
        const char* vs_use = tvs; { const char* vf = getenv("PSX_VS"); if (vf) vs_use = vf; }
        { const char* fl = getenv("PSX_FLAGS"); if (fl) { unsigned t = (unsigned)strtoul(fl, NULL, 16); g_topo_strip = !(t & 1); g_pnext = !(t & 2); g_dyn = !(t & 4); g_pushflag = !(t & 8); g_allstage = !!(t & 0x10); g_nodepth = !!(t & 0x20); g_nodepthclamp = !!(t & 0x40); g_onecolor = !!(t & 0x80); } }
        const char* frag = argv[argc - 1];
        const Bind* bb = rB; uint32_t nb = 7;
        static Bind fb[64];
        if (argc >= 5) {
            FILE* bf = fopen(argv[3], "r");
            if (!bf) { fprintf(stderr, "no binds file\n"); return 2; }
            char ln[128]; nb = 0;
            while (fgets(ln, sizeof ln, bf) && nb < 64) {
                unsigned sel, bind, cnt; char ty[64];
                if (sscanf(ln, "%u %u %63s %u", &sel, &bind, ty, &cnt) != 4) continue;
                VkDescriptorType t = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
                if (!strcmp(ty, "STORAGE_BUFFER")) t = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                else if (!strcmp(ty, "SAMPLER")) t = VK_DESCRIPTOR_TYPE_SAMPLER;
                else if (!strcmp(ty, "STORAGE_IMAGE")) t = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
                else if (!strcmp(ty, "UNIFORM_BUFFER")) t = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
                else if (!strcmp(ty, "COMBINED_IMAGE_SAMPLER")) t = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                fb[nb].sel = sel; fb[nb].bind = bind; fb[nb].type = t; fb[nb].count = cnt; nb++;
            }
            fclose(bf); bb = fb;
        }
        VkResult r = test_real("psx", dev, vs_use, frag, bb, nb, 2, cfa,
                  VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT);
        printf("psx exit=%d\n", (int)r);
        TerminateProcess(GetCurrentProcess(), r == VK_ERROR_UNKNOWN ? 0 : 1);
        return 0;
    }
    if (!strcmp(mode, "loop")) {
        static Bind fb[64];
        int nb = parse_binds(argv[2], fb, 64);
        if (nb < 0) return 2;
        memcpy(g_loop_b, fb, sizeof(fb)); g_loop_nb = nb;
        loop_proc(dev);
        printf("loop done"); fputc(10, stdout);
        TerminateProcess(GetCurrentProcess(), 0);
    }
    if (!strcmp(mode, "race")) {
        // race <dir> <frag> <binds> <nthreads>
        g_topo_strip = 1; g_pnext = 1; g_dyn = 1; g_pushflag = 1; g_allstage = 0;
        g_nodepth = 0; g_nodepthclamp = 0; g_onecolor = 0;
        static Bind fb[64];
        int nb = parse_binds(argv[4], fb, 64);
        if (nb < 0) { fprintf(stderr, "no binds"); fputc(10, stderr); return 2; }
        g_race_dev = dev; g_race_vs = tvs; g_race_ps = argv[3]; g_race_b = fb; g_race_nb = (uint32_t)nb;
        int nt = argc > 5 ? atoi(argv[5]) : 8;
        HANDLE th[32];
        for (int i = 0; i < nt && i < 32; i++) th[i] = CreateThread(NULL, 0, race_proc, NULL, 0, NULL);
        WaitForMultipleObjects(nt > 32 ? 32 : nt, th, TRUE, INFINITE);
        printf("race done"); fputc(10, stdout);
        TerminateProcess(GetCurrentProcess(), 0);
    }
    if (!strcmp(mode, "rect")) {
        test_rect("rect", dev, dir);
        return 0;
    }
    if (!strcmp(mode, "mod")) {
        char fp[512]; snprintf(fp, 512, "%s/%s", dir, argv[3]);
        VkShaderModule m = mkmod(dev, fp);
        printf("mod -> %p\n", (void*)(uintptr_t)m);
        return 0;
    }
    if (!strcmp(mode, "realB") || !strcmp(mode, "realAll"))
        test_real("realB", dev, vs6a8, ps49, rB, 7, 2, cfa,
                  VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT);
    return 0;
}
