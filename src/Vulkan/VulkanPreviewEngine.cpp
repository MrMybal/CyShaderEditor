#include "PrimitiveMeshes.h"
#include "TextureLoader.h"
#include <CyShaderEditor/ParameterAnnotations.h>
#include <CyShaderEditor/VulkanPreviewEngine.h>
#include <atomic>
#include <cmath>
#include <cstring>
#include <numeric>
#include <sstream>
#include <volk.h>

namespace CyShaderEditor {
namespace {
using namespace CyShaderConverter;
template <class T> T info(VkStructureType type) {
    T v{};
    v.sType = type;
    return v;
}
void check(VkResult r, const char *operation) {
    if (r != VK_SUCCESS)
        throw std::runtime_error(std::string(operation) + " (VkResult " + std::to_string(r) + ")");
}
struct Context {
    VkInstance instance{};
    VkDebugUtilsMessengerEXT messenger{};
    VkPhysicalDevice physical{};
    VkDevice device{};
    VkQueue queue{};
    std::uint32_t family = 0;
    VkPhysicalDeviceMemoryProperties memory{};
    VkPhysicalDeviceProperties properties{};
    VkCommandPool pool{};
    VkCommandBuffer command{};
    VkFence fence{};
    VkQueryPool queries{};
    VkPipelineCache cache{};
    std::atomic<std::uint32_t> validationErrors{0};
    bool validation = false, wireframe = false;
    static VKAPI_ATTR VkBool32 VKAPI_CALL debug(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                                VkDebugUtilsMessageTypeFlagsEXT,
                                                const VkDebugUtilsMessengerCallbackDataEXT *, void *user) {
        if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)
            static_cast<Context *>(user)->validationErrors.fetch_add(1);
        return VK_FALSE;
    }
    explicit Context(bool enableValidation) {
        try {
            if (volkInitialize() != VK_SUCCESS)
                throw VulkanUnavailable("Vulkan loader unavailable");
            std::uint32_t count = 0;
            check(vkEnumerateInstanceLayerProperties(&count, nullptr), "Enumerate layers");
            std::vector<VkLayerProperties> layers(count);
            check(vkEnumerateInstanceLayerProperties(&count, layers.data()), "Enumerate layers");
            validation = enableValidation && std::any_of(layers.begin(), layers.end(), [](const auto &l) {
                             return std::strcmp(l.layerName, "VK_LAYER_KHRONOS_validation") == 0;
                         });
            auto app = info<VkApplicationInfo>(VK_STRUCTURE_TYPE_APPLICATION_INFO);
            app.pApplicationName = "CyShaderEditor";
            app.apiVersion = VK_API_VERSION_1_3;
            const char *layer = "VK_LAYER_KHRONOS_validation";
            const char *extension = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
            auto create = info<VkInstanceCreateInfo>(VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO);
            create.pApplicationInfo = &app;
            if (validation) {
                create.enabledLayerCount = 1;
                create.ppEnabledLayerNames = &layer;
                create.enabledExtensionCount = 1;
                create.ppEnabledExtensionNames = &extension;
            }
#ifdef __APPLE__
            std::array<const char *, 2> appleExt = {VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME,
                                                    VK_EXT_DEBUG_UTILS_EXTENSION_NAME};
            create.enabledExtensionCount = validation ? 2 : 1;
            create.ppEnabledExtensionNames = appleExt.data();
            create.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
#endif
            auto result = vkCreateInstance(&create, nullptr, &instance);
            if (result != VK_SUCCESS)
                throw VulkanUnavailable("Vulkan 1.3 instance unavailable");
            volkLoadInstance(instance);
            if (validation) {
                auto m = info<VkDebugUtilsMessengerCreateInfoEXT>(
                    VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT);
                m.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
                m.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                                VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                                VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
                m.pfnUserCallback = debug;
                m.pUserData = this;
                check(vkCreateDebugUtilsMessengerEXT(instance, &m, nullptr, &messenger), "Debug messenger");
            }
            check(vkEnumeratePhysicalDevices(instance, &count, nullptr), "Enumerate GPU");
            std::vector<VkPhysicalDevice> devices(count);
            check(vkEnumeratePhysicalDevices(instance, &count, devices.data()), "Enumerate GPU");
            for (auto candidate : devices) {
                VkPhysicalDeviceProperties prop{};
                vkGetPhysicalDeviceProperties(candidate, &prop);
                if (prop.apiVersion < VK_API_VERSION_1_3)
                    continue;
                auto feature13 = info<VkPhysicalDeviceVulkan13Features>(
                    VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES);
                auto features = info<VkPhysicalDeviceFeatures2>(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2);
                features.pNext = &feature13;
                vkGetPhysicalDeviceFeatures2(candidate, &features);
                if (!feature13.dynamicRendering)
                    continue;
                std::uint32_t n = 0;
                vkGetPhysicalDeviceQueueFamilyProperties(candidate, &n, nullptr);
                std::vector<VkQueueFamilyProperties> families(n);
                vkGetPhysicalDeviceQueueFamilyProperties(candidate, &n, families.data());
                for (std::uint32_t i = 0; i < n; ++i)
                    if ((families[i].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) ==
                            (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT) &&
                        families[i].timestampValidBits > 0) {
                        physical = candidate;
                        family = i;
                        properties = prop;
                        wireframe = features.features.fillModeNonSolid != 0;
                        break;
                    }
                if (physical)
                    break;
            }
            if (!physical)
                throw VulkanUnavailable("No Vulkan 1.3 graphics/compute GPU with timestamps");
            const float priority = 1;
            auto q = info<VkDeviceQueueCreateInfo>(VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO);
            q.queueFamilyIndex = family;
            q.queueCount = 1;
            q.pQueuePriorities = &priority;
            auto enabled13 =
                info<VkPhysicalDeviceVulkan13Features>(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES);
            enabled13.dynamicRendering = VK_TRUE;
            auto dc = info<VkDeviceCreateInfo>(VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO);
            dc.pNext = &enabled13;
            dc.queueCreateInfoCount = 1;
            dc.pQueueCreateInfos = &q;
            VkPhysicalDeviceFeatures enabled{};
            enabled.fillModeNonSolid = wireframe;
            enabled.fragmentStoresAndAtomics = VK_TRUE;
            enabled.vertexPipelineStoresAndAtomics = VK_TRUE;
            dc.pEnabledFeatures = &enabled;
            check(vkCreateDevice(physical, &dc, nullptr, &device), "Create Vulkan device");
            volkLoadDevice(device);
            vkGetDeviceQueue(device, family, 0, &queue);
            vkGetPhysicalDeviceMemoryProperties(physical, &memory);
            auto pc = info<VkCommandPoolCreateInfo>(VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO);
            pc.queueFamilyIndex = family;
            pc.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
            check(vkCreateCommandPool(device, &pc, nullptr, &pool), "Command pool");
            auto ca = info<VkCommandBufferAllocateInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO);
            ca.commandPool = pool;
            ca.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            ca.commandBufferCount = 1;
            check(vkAllocateCommandBuffers(device, &ca, &command), "Command buffer");
            auto fc = info<VkFenceCreateInfo>(VK_STRUCTURE_TYPE_FENCE_CREATE_INFO);
            check(vkCreateFence(device, &fc, nullptr, &fence), "Fence");
            auto qc = info<VkQueryPoolCreateInfo>(VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO);
            qc.queryType = VK_QUERY_TYPE_TIMESTAMP;
            qc.queryCount = 2;
            check(vkCreateQueryPool(device, &qc, nullptr, &queries), "Timestamp queries");
            auto cc = info<VkPipelineCacheCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO);
            check(vkCreatePipelineCache(device, &cc, nullptr, &cache), "Pipeline cache");
        } catch (...) {
            cleanup();
            throw;
        }
    }
    ~Context() { cleanup(); }
    void cleanup() {
        if (device) {
            vkDeviceWaitIdle(device);
            if (cache)
                vkDestroyPipelineCache(device, cache, nullptr);
            if (queries)
                vkDestroyQueryPool(device, queries, nullptr);
            if (fence)
                vkDestroyFence(device, fence, nullptr);
            if (pool)
                vkDestroyCommandPool(device, pool, nullptr);
            vkDestroyDevice(device, nullptr);
            device = nullptr;
        }
        if (messenger)
            vkDestroyDebugUtilsMessengerEXT(instance, messenger, nullptr);
        if (instance)
            vkDestroyInstance(instance, nullptr);
    }
    std::uint32_t memoryType(std::uint32_t bits, VkMemoryPropertyFlags flags) const {
        for (std::uint32_t i = 0; i < memory.memoryTypeCount; ++i)
            if ((bits & (1u << i)) && (memory.memoryTypes[i].propertyFlags & flags) == flags)
                return i;
        throw std::runtime_error("Required Vulkan memory type unavailable");
    }
    void begin() {
        check(vkResetCommandBuffer(command, 0), "Reset command");
        auto b = info<VkCommandBufferBeginInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO);
        b.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(command, &b), "Begin command");
    }
    void end() {
        check(vkEndCommandBuffer(command), "End command");
        check(vkResetFences(device, 1, &fence), "Reset fence");
        auto s = info<VkSubmitInfo>(VK_STRUCTURE_TYPE_SUBMIT_INFO);
        s.commandBufferCount = 1;
        s.pCommandBuffers = &command;
        check(vkQueueSubmit(queue, 1, &s, fence), "Submit GPU");
        check(vkWaitForFences(device, 1, &fence, VK_TRUE, 5000000000ULL), "GPU fence timeout");
    }
};
struct Buffer {
    Context *ctx;
    VkBuffer buffer{};
    VkDeviceMemory memory{};
    void *mapped = nullptr;
    VkDeviceSize size;
    Buffer(Context &c, VkDeviceSize bytes, VkBufferUsageFlags usage)
        : ctx(&c), size(std::max<VkDeviceSize>(bytes, 16)) {
        if (size > 64 * 1024 * 1024)
            throw std::runtime_error("Buffer exceeds 64 MiB preview budget");
        try {
            auto b = info<VkBufferCreateInfo>(VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO);
            b.size = size;
            b.usage = usage;
            check(vkCreateBuffer(c.device, &b, nullptr, &buffer), "Create buffer");
            VkMemoryRequirements req{};
            vkGetBufferMemoryRequirements(c.device, buffer, &req);
            auto a = info<VkMemoryAllocateInfo>(VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO);
            a.allocationSize = req.size;
            a.memoryTypeIndex = c.memoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                                     VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            check(vkAllocateMemory(c.device, &a, nullptr, &memory), "Allocate buffer");
            check(vkBindBufferMemory(c.device, buffer, memory, 0), "Bind buffer");
            check(vkMapMemory(c.device, memory, 0, size, 0, &mapped), "Map buffer");
            std::memset(mapped, 0, static_cast<std::size_t>(size));
        } catch (...) {
            release();
            throw;
        }
    }
    ~Buffer() { release(); }
    void release() {
        if (mapped)
            vkUnmapMemory(ctx->device, memory);
        if (buffer)
            vkDestroyBuffer(ctx->device, buffer, nullptr);
        if (memory)
            vkFreeMemory(ctx->device, memory, nullptr);
    }
};
struct Image {
    Context *ctx;
    VkImage image{};
    VkImageView view{};
    VkDeviceMemory memory{};
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    int width, height;
    VkFormat format;
    bool depth;
    Image(Context &c, int w, int h, VkFormat f, VkImageUsageFlags usage, bool isDepth = false)
        : ctx(&c), width(w), height(h), format(f), depth(isDepth) {
        try {
            auto i = info<VkImageCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO);
            i.imageType = VK_IMAGE_TYPE_2D;
            i.format = f;
            i.extent = {static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h), 1};
            i.mipLevels = 1;
            i.arrayLayers = 1;
            i.samples = VK_SAMPLE_COUNT_1_BIT;
            i.tiling = VK_IMAGE_TILING_OPTIMAL;
            i.usage = usage;
            check(vkCreateImage(c.device, &i, nullptr, &image), "Create image");
            VkMemoryRequirements req{};
            vkGetImageMemoryRequirements(c.device, image, &req);
            auto a = info<VkMemoryAllocateInfo>(VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO);
            a.allocationSize = req.size;
            a.memoryTypeIndex = c.memoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            check(vkAllocateMemory(c.device, &a, nullptr, &memory), "Allocate image");
            check(vkBindImageMemory(c.device, image, memory, 0), "Bind image");
            auto v = info<VkImageViewCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO);
            v.image = image;
            v.viewType = VK_IMAGE_VIEW_TYPE_2D;
            v.format = f;
            v.subresourceRange = {static_cast<VkImageAspectFlags>(depth ? VK_IMAGE_ASPECT_DEPTH_BIT
                                                                        : VK_IMAGE_ASPECT_COLOR_BIT),
                                  0, 1, 0, 1};
            check(vkCreateImageView(c.device, &v, nullptr, &view), "Image view");
        } catch (...) {
            release();
            throw;
        }
    }
    ~Image() { release(); }
    void release() {
        if (view)
            vkDestroyImageView(ctx->device, view, nullptr);
        if (image)
            vkDestroyImage(ctx->device, image, nullptr);
        if (memory)
            vkFreeMemory(ctx->device, memory, nullptr);
    }
    void transition(VkImageLayout next) {
        auto b = info<VkImageMemoryBarrier>(VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER);
        b.srcAccessMask =
            layout == VK_IMAGE_LAYOUT_UNDEFINED ? 0 : VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_MEMORY_READ_BIT;
        b.dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_MEMORY_READ_BIT;
        b.oldLayout = layout;
        b.newLayout = next;
        b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image;
        b.subresourceRange = {
            static_cast<VkImageAspectFlags>(depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT), 0,
            1, 0, 1};
        vkCmdPipelineBarrier(ctx->command, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                             VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
        layout = next;
    }
};
VkDescriptorType descriptorType(ResourceKind k) {
    switch (k) {
    case ResourceKind::UniformBuffer:
        return VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    case ResourceKind::StorageBuffer:
        return VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    case ResourceKind::SampledImage:
        return VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    case ResourceKind::SeparateImage:
        return VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    case ResourceKind::Sampler:
        return VK_DESCRIPTOR_TYPE_SAMPLER;
    case ResourceKind::StorageImage:
        return VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    default:
        throw std::runtime_error("Unsupported preview descriptor kind");
    }
}
struct BoundResource {
    ResourceBinding reflection;
    VkDescriptorType type{};
    std::vector<std::unique_ptr<Buffer>> buffers;
    std::vector<std::unique_ptr<Image>> images;
};
struct ReflectedPipeline {
    Context &ctx;
    std::shared_ptr<const CompiledPassArtifact> artifact;
    VkPipeline pipeline{};
    VkPipelineLayout layout{};
    VkDescriptorPool pool{};
    VkSampler sampler{};
    std::vector<VkDescriptorSetLayout> setLayouts;
    std::vector<VkDescriptorSet> sets;
    std::vector<BoundResource> resources;
    std::vector<ResourceBinding> pushConstants;
    std::vector<std::byte> pushData;
    std::unique_ptr<Buffer> vertices;
    std::vector<MeshVertex> mesh;
    std::size_t vertexCount = 3;
    bool compute = false, meshMode = false;
    VkShaderModule module(const std::vector<std::uint32_t> &spirv) {
        auto c = info<VkShaderModuleCreateInfo>(VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO);
        c.codeSize = spirv.size() * sizeof(std::uint32_t);
        c.pCode = spirv.data();
        VkShaderModule m{};
        check(vkCreateShaderModule(ctx.device, &c, nullptr, &m), "Shader module");
        return m;
    }
    ReflectedPipeline(Context &c, std::shared_ptr<const CompiledPassArtifact> a,
                      const PreviewSettings &settings)
        : ctx(c), artifact(std::move(a)), compute(artifact->compute),
          meshMode(settings.mode == PreviewMode::Mesh3D) {
        try {
            if (settings.channel == PreviewChannel::Normals || settings.channel == PreviewChannel::UVs) {
                auto debugArtifact = std::make_shared<CompiledPassArtifact>(*artifact);
                ShaderConverter converter;
                ConvertOptions options;
                options.sourceLanguage = ShaderLanguage::Glsl;
                options.targetLanguage = ShaderLanguage::Spirv;
                options.stage = ShaderStage::Fragment;
                options.emitSpirv = true;
                const std::string source = settings.channel == PreviewChannel::Normals
                                               ? "#version 450\nlayout(location=0) in vec3 normal; "
                                                 "layout(location=0) out vec4 color; void "
                                                 "main(){color=vec4(normalize(normal)*0.5+0.5,1);}"
                                               : "#version 450\nlayout(location=0) in vec2 uv; "
                                                 "layout(location=0) out vec4 color; void "
                                                 "main(){color=vec4(uv,0,1);}";
                debugArtifact->compiled = converter.Convert(source, options);
                debugArtifact->vertex = {};
                debugArtifact->graph = {};
                if (!debugArtifact->compiled.success)
                    throw std::runtime_error("Debug shader compilation failed");
                artifact = std::move(debugArtifact);
                compute = false;
            }
            auto reflected = artifact->compiled.reflection.resources;
            for (const auto &r : artifact->vertex.reflection.resources) {
                auto it = std::find_if(reflected.begin(), reflected.end(), [&](const auto &x) {
                    return x.kind == r.kind && x.binding == r.binding && x.descriptorSet == r.descriptorSet;
                });
                if (it == reflected.end())
                    reflected.push_back(r);
                else if (it->byteSize != r.byteSize)
                    throw std::runtime_error("Vertex/fragment descriptor layout conflict");
            }
            std::uint32_t setCount = 0, pushSize = 0;
            for (const auto &r : reflected) {
                if (r.kind == ResourceKind::PushConstant) {
                    pushSize = std::max(pushSize, r.byteSize);
                    pushConstants.push_back(r);
                } else {
                    if (r.descriptorSet >= ctx.properties.limits.maxBoundDescriptorSets || r.count == 0 ||
                        r.count > 256)
                        throw std::runtime_error("Descriptor limits exceeded or runtime "
                                                 "descriptor array unsupported");
                    setCount = std::max(setCount, r.descriptorSet + 1);
                }
            }
            if (pushSize > ctx.properties.limits.maxPushConstantsSize)
                throw std::runtime_error("Push constants exceed device limit");
            pushData.resize(pushSize);
            auto sc = info<VkSamplerCreateInfo>(VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO);
            sc.magFilter = VK_FILTER_LINEAR;
            sc.minFilter = VK_FILTER_LINEAR;
            sc.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
            sc.addressModeU = sc.addressModeV = sc.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            sc.maxLod = 1;
            check(vkCreateSampler(ctx.device, &sc, nullptr, &sampler), "Sampler");
            std::map<VkDescriptorType, std::uint32_t> counts;
            for (std::uint32_t s = 0; s < setCount; ++s) {
                std::vector<VkDescriptorSetLayoutBinding> bindings;
                std::set<std::uint32_t> used;
                for (const auto &r : reflected)
                    if (r.kind != ResourceKind::PushConstant && r.descriptorSet == s) {
                        if (!used.insert(r.binding).second)
                            throw std::runtime_error("Conflicting reflected descriptor bindings");
                        const auto type = descriptorType(r.kind);
                        bindings.push_back({r.binding, type, r.count, VK_SHADER_STAGE_ALL, nullptr});
                        counts[type] += r.count;
                    }
                auto l = info<VkDescriptorSetLayoutCreateInfo>(
                    VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO);
                l.bindingCount = static_cast<std::uint32_t>(bindings.size());
                l.pBindings = bindings.data();
                VkDescriptorSetLayout handle{};
                check(vkCreateDescriptorSetLayout(ctx.device, &l, nullptr, &handle),
                      "Reflected descriptor layout");
                setLayouts.push_back(handle);
            }
            VkPushConstantRange range{VK_SHADER_STAGE_ALL, 0, pushSize};
            auto lc = info<VkPipelineLayoutCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO);
            lc.setLayoutCount = setCount;
            lc.pSetLayouts = setLayouts.data();
            if (pushSize) {
                lc.pushConstantRangeCount = 1;
                lc.pPushConstantRanges = &range;
            }
            check(vkCreatePipelineLayout(ctx.device, &lc, nullptr, &layout), "Reflected pipeline layout");
            if (setCount) {
                std::vector<VkDescriptorPoolSize> sizes;
                for (auto [type, n] : counts)
                    sizes.push_back({type, n});
                auto p = info<VkDescriptorPoolCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO);
                p.maxSets = setCount;
                p.poolSizeCount = static_cast<std::uint32_t>(sizes.size());
                p.pPoolSizes = sizes.data();
                check(vkCreateDescriptorPool(ctx.device, &p, nullptr, &pool), "Descriptor pool");
                sets.resize(setCount);
                auto alloc =
                    info<VkDescriptorSetAllocateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO);
                alloc.descriptorPool = pool;
                alloc.descriptorSetCount = setCount;
                alloc.pSetLayouts = setLayouts.data();
                check(vkAllocateDescriptorSets(ctx.device, &alloc, sets.data()), "Descriptor sets");
            }
            for (const auto &r : reflected) {
                if (r.kind == ResourceKind::PushConstant)
                    continue;
                BoundResource bound;
                bound.reflection = r;
                bound.type = descriptorType(r.kind);
                std::vector<VkDescriptorBufferInfo> bufferInfos;
                std::vector<VkDescriptorImageInfo> imageInfos;
                for (std::uint32_t i = 0; i < r.count; ++i) {
                    if (r.kind == ResourceKind::UniformBuffer || r.kind == ResourceKind::StorageBuffer) {
                        auto size = r.kind == ResourceKind::UniformBuffer
                                        ? std::max(16u, r.byteSize)
                                        : std::max<std::uint32_t>(r.byteSize,
                                                                  static_cast<std::uint32_t>(
                                                                      settings.width * settings.height * 16));
                        if (r.kind == ResourceKind::UniformBuffer &&
                            size > ctx.properties.limits.maxUniformBufferRange)
                            throw std::runtime_error("Uniform buffer exceeds device range");
                        bound.buffers.push_back(std::make_unique<Buffer>(
                            ctx, size,
                            r.kind == ResourceKind::UniformBuffer ? VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT
                                                                  : VK_BUFFER_USAGE_STORAGE_BUFFER_BIT));
                        bufferInfos.push_back({bound.buffers.back()->buffer, 0, bound.buffers.back()->size});
                    } else {
                        Image *image = nullptr;
                        if (r.kind != ResourceKind::Sampler) {
                            if (r.imageArrayed || r.imageMultisampled || r.imageDepth ||
                                (!r.imageDimension.empty() && r.imageDimension != "2D" &&
                                 r.imageDimension != "Dim2D"))
                                throw std::runtime_error("Preview currently requires "
                                                         "non-array, non-depth 2D images");
                            int w = settings.width, h = settings.height;
                            TexturePixels pixels;
                            const bool storage = r.kind == ResourceKind::StorageImage;
                            if (storage && r.imageFormat != 0 && r.imageFormat != 1)
                                throw std::runtime_error("Preview storage images require rgba32f");
                            if (!storage) {
                                auto it = settings.textures.find(r.name);
                                if (it != settings.textures.end() && !it->second.empty())
                                    pixels = loadTexture(it->second);
                                else {
                                    pixels.width = 64;
                                    pixels.height = 64;
                                    pixels.rgba.resize(64 * 64 * 4);
                                    for (int y = 0; y < 64; ++y)
                                        for (int x = 0; x < 64; ++x) {
                                            const auto offset = static_cast<std::size_t>(y * 64 + x) * 4;
                                            const float checker = ((x / 8 + y / 8) % 2) ? 0.1f : 0.8f;
                                            for (std::size_t ch = 0; ch < 4; ++ch)
                                                pixels.rgba[offset + ch] = ch == 3 ? 1 : checker;
                                        }
                                }
                                w = pixels.width;
                                h = pixels.height;
                            }
                            bound.images.push_back(std::make_unique<Image>(
                                ctx, w, h, VK_FORMAT_R32G32B32A32_SFLOAT,
                                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                                    VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT));
                            image = bound.images.back().get();
                            ctx.begin();
                            image->transition(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
                            std::unique_ptr<Buffer> upload;
                            if (storage) {
                                VkClearColorValue zero{};
                                VkImageSubresourceRange sub{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                                vkCmdClearColorImage(ctx.command, image->image,
                                                     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &sub);
                            } else {
                                upload = std::make_unique<Buffer>(ctx, pixels.rgba.size() * sizeof(float),
                                                                  VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
                                std::memcpy(upload->mapped, pixels.rgba.data(),
                                            pixels.rgba.size() * sizeof(float));
                                VkBufferImageCopy copy{};
                                copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
                                copy.imageExtent = {static_cast<std::uint32_t>(w),
                                                    static_cast<std::uint32_t>(h), 1};
                                vkCmdCopyBufferToImage(ctx.command, upload->buffer, image->image,
                                                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
                            }
                            image->transition(storage ? VK_IMAGE_LAYOUT_GENERAL
                                                      : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
                            ctx.end();
                        }
                        imageInfos.push_back({sampler, image ? image->view : VK_NULL_HANDLE,
                                              image ? image->layout : VK_IMAGE_LAYOUT_UNDEFINED});
                    }
                }
                auto write = info<VkWriteDescriptorSet>(VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET);
                write.dstSet = sets[r.descriptorSet];
                write.dstBinding = r.binding;
                write.descriptorCount = r.count;
                write.descriptorType = bound.type;
                write.pBufferInfo = bufferInfos.data();
                write.pImageInfo = imageInfos.data();
                vkUpdateDescriptorSets(ctx.device, 1, &write, 0, nullptr);
                resources.push_back(std::move(bound));
            }
            VkShaderModule primary = module(artifact->compiled.spirv);
            std::unique_ptr<VkShaderModule, std::function<void(VkShaderModule *)>> primaryOwner(
                &primary, [&](VkShaderModule *m) { vkDestroyShaderModule(ctx.device, *m, nullptr); });
            auto stage =
                info<VkPipelineShaderStageCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO);
            stage.stage = compute ? VK_SHADER_STAGE_COMPUTE_BIT : VK_SHADER_STAGE_FRAGMENT_BIT;
            stage.module = primary;
            const auto &entries = artifact->compiled.reflection.entryPoints;
            const std::string entry = entries.empty() ? "main" : entries.front().name;
            stage.pName = entry.c_str();
            if (compute) {
                auto p = info<VkComputePipelineCreateInfo>(VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO);
                p.stage = stage;
                p.layout = layout;
                check(vkCreateComputePipelines(ctx.device, ctx.cache, 1, &p, nullptr, &pipeline),
                      "Compute pipeline");
            } else {
                std::vector<std::uint32_t> vert = artifact->vertex.spirv;
                std::string vertexEntry = "main";
                if (vert.empty()) {
                    std::ostringstream src;
                    src << "#version 450\nlayout(location=0) in vec3 position; "
                           "layout(location=1) in vec3 normal; layout(location=2) in "
                           "vec2 uv;\n";
                    for (const auto &input : artifact->compiled.reflection.inputs)
                        if (!input.builtIn) {
                            if (input.type.scalarType != "float" || input.type.columns != 1)
                                throw std::runtime_error("Stock preview vertex adapter "
                                                         "requires float scalar/vector inputs");
                            auto lanes = input.type.vectorSize;
                            src << "layout(location=" << input.location << ") out "
                                << (lanes == 1 ? "float" : "vec" + std::to_string(lanes)) << " vary"
                                << input.location << ";\n";
                        }
                    src << "void main(){";
                    if (meshMode)
                        src << "gl_Position=vec4(position.xy,-position.z*0.25+0.5,1);";
                    else
                        src << "vec2 p=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2); "
                               "gl_Position=vec4(p*2-1,0,1);";
                    for (const auto &input : artifact->compiled.reflection.inputs)
                        if (!input.builtIn) {
                            auto name = input.name + input.semantic;
                            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char ch) {
                                return static_cast<char>(std::tolower(ch));
                            });
                            const auto n = input.type.vectorSize;
                            const std::string base = name.find("normal") != std::string::npos ? "normal"
                                                     : name.find("position") != std::string::npos
                                                         ? "position"
                                                         : "vec3(uv,0)";
                            src << "vary" << input.location << "="
                                << (n == 4   ? "vec4(" + base + ",1)"
                                    : n == 3 ? base
                                    : n == 2 ? "(" + base + ").xy"
                                             : "(" + base + ").x")
                                << ";";
                        }
                    src << "}\n";
                    ShaderConverter converter;
                    ConvertOptions o;
                    o.sourceLanguage = ShaderLanguage::Glsl;
                    o.targetLanguage = ShaderLanguage::Spirv;
                    o.stage = ShaderStage::Vertex;
                    o.emitSpirv = true;
                    auto result = converter.Convert(src.str(), o);
                    if (!result.success)
                        throw std::runtime_error(
                            "Stock vertex adapter failed: " +
                            (result.diagnostics.empty() ? src.str() : result.diagnostics.front().message));
                    vert = std::move(result.spirv);
                } else if (!artifact->vertex.reflection.entryPoints.empty())
                    vertexEntry = artifact->vertex.reflection.entryPoints.front().name;
                VkShaderModule vertex = module(vert);
                std::unique_ptr<VkShaderModule, std::function<void(VkShaderModule *)>> vertexOwner(
                    &vertex, [&](VkShaderModule *m) { vkDestroyShaderModule(ctx.device, *m, nullptr); });
                auto vs = stage;
                vs.stage = VK_SHADER_STAGE_VERTEX_BIT;
                vs.module = vertex;
                vs.pName = vertexEntry.c_str();
                const std::array stages = {vs, stage};
                mesh = meshMode ? primitiveMesh(settings.mesh) : primitiveMesh("Plane");
                if (!meshMode) {
                    mesh[0] = MeshVertex{{-1, -1, 0}, {0, 0, 1}, {0, 0}};
                    mesh[1] = MeshVertex{{3, -1, 0}, {0, 0, 1}, {2, 0}};
                    mesh[2] = MeshVertex{{-1, 3, 0}, {0, 0, 1}, {0, 2}};
                    mesh.resize(3);
                }
                vertexCount = mesh.size();
                vertices = std::make_unique<Buffer>(ctx, mesh.size() * sizeof(MeshVertex),
                                                    VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
                std::memcpy(vertices->mapped, mesh.data(), mesh.size() * sizeof(MeshVertex));
                auto vi = info<VkPipelineVertexInputStateCreateInfo>(
                    VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO);
                VkVertexInputBindingDescription binding{0, sizeof(MeshVertex), VK_VERTEX_INPUT_RATE_VERTEX};
                const std::array<VkVertexInputAttributeDescription, 3> attrs = {
                    {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0},
                     {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12},
                     {2, 0, VK_FORMAT_R32G32_SFLOAT, 24}}};
                vi.vertexBindingDescriptionCount = 1;
                vi.pVertexBindingDescriptions = &binding;
                vi.vertexAttributeDescriptionCount = 3;
                vi.pVertexAttributeDescriptions = attrs.data();
                auto ia = info<VkPipelineInputAssemblyStateCreateInfo>(
                    VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO);
                ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
                auto viewport = info<VkPipelineViewportStateCreateInfo>(
                    VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO);
                viewport.viewportCount = 1;
                viewport.scissorCount = 1;
                auto raster = info<VkPipelineRasterizationStateCreateInfo>(
                    VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO);
                raster.polygonMode = settings.channel == PreviewChannel::Wireframe && ctx.wireframe
                                         ? VK_POLYGON_MODE_LINE
                                         : VK_POLYGON_MODE_FILL;
                raster.cullMode = VK_CULL_MODE_NONE;
                raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
                raster.lineWidth = 1;
                auto ms = info<VkPipelineMultisampleStateCreateInfo>(
                    VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO);
                ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
                auto depth = info<VkPipelineDepthStencilStateCreateInfo>(
                    VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO);
                depth.depthTestEnable = meshMode;
                depth.depthWriteEnable = meshMode;
                depth.depthCompareOp = VK_COMPARE_OP_LESS;
                VkPipelineColorBlendAttachmentState blend{};
                blend.colorWriteMask = 0xf;
                auto cb = info<VkPipelineColorBlendStateCreateInfo>(
                    VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO);
                cb.attachmentCount = 1;
                cb.pAttachments = &blend;
                const std::array dynamicStates = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
                auto dynamic = info<VkPipelineDynamicStateCreateInfo>(
                    VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO);
                dynamic.dynamicStateCount = 2;
                dynamic.pDynamicStates = dynamicStates.data();
                VkFormat format = VK_FORMAT_R32G32B32A32_SFLOAT;
                auto rendering =
                    info<VkPipelineRenderingCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO);
                rendering.colorAttachmentCount = 1;
                rendering.pColorAttachmentFormats = &format;
                rendering.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT;
                auto p = info<VkGraphicsPipelineCreateInfo>(VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO);
                p.pNext = &rendering;
                p.stageCount = 2;
                p.pStages = stages.data();
                p.pVertexInputState = &vi;
                p.pInputAssemblyState = &ia;
                p.pViewportState = &viewport;
                p.pRasterizationState = &raster;
                p.pMultisampleState = &ms;
                p.pDepthStencilState = &depth;
                p.pColorBlendState = &cb;
                p.pDynamicState = &dynamic;
                p.layout = layout;
                check(vkCreateGraphicsPipelines(ctx.device, ctx.cache, 1, &p, nullptr, &pipeline),
                      "Graphics pipeline");
            }
        } catch (...) {
            cleanup();
            throw;
        }
    }
    ~ReflectedPipeline() { cleanup(); }
    void cleanup() {
        if (pipeline)
            vkDestroyPipeline(ctx.device, pipeline, nullptr);
        if (layout)
            vkDestroyPipelineLayout(ctx.device, layout, nullptr);
        if (pool)
            vkDestroyDescriptorPool(ctx.device, pool, nullptr);
        for (auto l : setLayouts)
            vkDestroyDescriptorSetLayout(ctx.device, l, nullptr);
        if (sampler)
            vkDestroySampler(ctx.device, sampler, nullptr);
    }
    static CyNodalGraphShader::Value valueFor(std::string_view name, const PreviewSettings &s) {
        using CyNodalGraphShader::Value;
        if (name == "iTime" || name == "uTime")
            return Value(s.time);
        if (name == "uDeltaTime" || name == "iTimeDelta")
            return Value(s.deltaTime);
        if (name == "uFrame" || name == "iFrame")
            return Value(static_cast<double>(s.frame));
        if (name == "uResolution" || name == "iResolution" || name == "uRectSize")
            return Value{static_cast<double>(s.width), static_cast<double>(s.height), 1};
        if (name == "uMouse" || name == "iMouse")
            return Value{s.mouse[0], s.mouse[1], s.mouse[2], s.mouse[3]};
        if (name == "DispatchExtent")
            return Value{static_cast<double>(s.width), static_cast<double>(s.height), 1};
        if (name == "uDpiScale")
            return Value(1);
        if (name == "uPressed")
            return Value(s.mouse[2]);
        if (name == "uHover")
            return Value(s.mouse[0] >= 0 && s.mouse[1] >= 0 ? 1 : 0);
        if (name == "uLightDir")
            return Value{-0.4, 0.7, 1};
        if (name == "uCameraPos") {
            auto p = cyui::cameraPosition(s.camera);
            return Value{p.x, p.y, p.z};
        }
        if (name == "uView" || name == "uProj" || name == "uViewProj" || name == "uModel") {
            Value v;
            v.size = 16;
            auto m = cyui::cameraViewMatrix(s.camera);
            std::array<double, 16> projection{};
            const double f = 1 / std::tan(0.3926990817), nearPlane = 0.01, farPlane = 1000;
            projection[0] = f * static_cast<double>(s.height) / s.width;
            projection[5] = -f;
            projection[10] = farPlane / (nearPlane - farPlane);
            projection[11] = -1;
            projection[14] = farPlane * nearPlane / (nearPlane - farPlane);
            for (std::size_t i = 0; i < 16; ++i) {
                if (name == "uView")
                    v.data[i] = m[i];
                else if (name == "uProj")
                    v.data[i] = projection[i];
                else if (name == "uModel")
                    v.data[i] = i % 5 == 0 ? 1 : 0;
                else
                    for (std::size_t k = 0; k < 4; ++k)
                        v.data[i] += projection[k * 4 + i % 4] * m[(i / 4) * 4 + k];
            }
            return v;
        }
        auto it = s.parameters.find(std::string(name));
        if (it != s.parameters.end())
            return it->second;
        if (name == "uExposure")
            return Value(1);
        if (name == "uTint" || name == "uBaseColor")
            return Value{0.85, 0.25, 0.15, 1};
        if (name == "uRoughness")
            return Value(0.35);
        return Value(0);
    }
    static void pack(std::byte *destination, std::size_t capacity, const std::vector<BufferMember> &members,
                     const PreviewSettings &s, std::size_t base = 0) {
        for (const auto &m : members) {
            const auto offset = base + m.offset;
            if (offset >= capacity)
                continue;
            if (!m.members.empty()) {
                pack(destination, capacity, m.members, s, offset);
                continue;
            }
            auto value = valueFor(m.name, s);
            const auto scalarBytes = std::max(1u, m.type.bitWidth / 8);
            const auto rows = m.type.vectorSize, columns = m.type.columns;
            for (std::uint32_t col = 0; col < columns; ++col)
                for (std::uint32_t row = 0; row < rows; ++row) {
                    const auto lane = static_cast<std::size_t>(col * rows + row);
                    auto position = offset + lane * scalarBytes;
                    if (columns > 1 && m.matrixStride)
                        position = offset +
                                   (m.matrixLayout == MatrixLayout::RowMajor ? row : col) * m.matrixStride +
                                   (m.matrixLayout == MatrixLayout::RowMajor ? col : row) * scalarBytes;
                    if (position + scalarBytes > capacity)
                        continue;
                    const double number = lane < value.size ? value.data[lane]
                                          : value.size == 1 ? value.data[0]
                                                            : 0;
                    if (m.type.scalarType == "uint" || m.type.scalarType == "uint32_t" ||
                        m.type.scalarType == "bool") {
                        const auto x = static_cast<std::uint32_t>(std::max(number, 0.0));
                        std::memcpy(destination + position, &x, std::min<std::size_t>(scalarBytes, 4));
                    } else if (m.type.scalarType == "int" || m.type.scalarType == "int32_t") {
                        const auto x = static_cast<std::int32_t>(number);
                        std::memcpy(destination + position, &x, std::min<std::size_t>(scalarBytes, 4));
                    } else if (scalarBytes == 8)
                        std::memcpy(destination + position, &number, 8);
                    else {
                        const auto x = static_cast<float>(number);
                        std::memcpy(destination + position, &x, std::min<std::size_t>(scalarBytes, 4));
                    }
                }
        }
    }
    void update(PreviewSettings settings) {
        for (const auto &instruction : artifact->graph.preshader.instructions) {
            if (instruction.op == CyNodalGraphShader::Op::Uniform) {
                auto value = valueFor(instruction.symbol, settings);
                value.size = static_cast<std::uint8_t>(instruction.type.lanes());
                settings.parameters[instruction.symbol] = value;
            }
        }
        if (!artifact->graph.preshader.outputs.empty()) {
            auto evaluated = artifact->graph.preshader.evaluate(settings.parameters);
            settings.parameters.insert(evaluated.begin(), evaluated.end());
        }
        for (auto &r : resources)
            if (r.reflection.kind == ResourceKind::UniformBuffer)
                for (auto &buffer : r.buffers) {
                    std::memset(buffer->mapped, 0, static_cast<std::size_t>(buffer->size));
                    pack(static_cast<std::byte *>(buffer->mapped), static_cast<std::size_t>(buffer->size),
                         r.reflection.members, settings);
                }
        std::fill(pushData.begin(), pushData.end(), std::byte{});
        for (const auto &p : pushConstants)
            pack(pushData.data(), pushData.size(), p.members, settings);
        if (meshMode && vertices) {
            auto *dst = static_cast<MeshVertex *>(vertices->mapped);
            const float yaw = static_cast<float>(settings.camera.yaw),
                        pitch = static_cast<float>(settings.camera.pitch);
            const float scale = static_cast<float>(3 / std::max(settings.camera.distance, 0.5));
            auto rotate = [&](std::array<float, 3> p) {
                const float x = p[0] * std::cos(yaw) + p[2] * std::sin(yaw),
                            z = -p[0] * std::sin(yaw) + p[2] * std::cos(yaw);
                return std::array<float, 3>{x, p[1] * std::cos(pitch) - z * std::sin(pitch),
                                            p[1] * std::sin(pitch) + z * std::cos(pitch)};
            };
            for (std::size_t i = 0; i < mesh.size(); ++i) {
                dst[i] = mesh[i];
                dst[i].position = rotate(mesh[i].position);
                dst[i].normal = rotate(mesh[i].normal);
                for (auto &component : dst[i].position)
                    component *= scale;
            }
        }
    }
};
struct Renderer {
    std::unique_ptr<Context> ownedContext;
    Context &ctx;
    std::unique_ptr<ReflectedPipeline> active;
    std::vector<std::unique_ptr<Renderer>> chain;
    std::unique_ptr<Image> target, depth, history;
    Image *lastOutput = nullptr;
    std::unique_ptr<Buffer> readback;
    std::unique_ptr<Buffer> background;
    TexturePixels environmentPixels;
    fs::path environmentPath;
    int width = 0, height = 0;
    explicit Renderer(bool validation)
        : ownedContext(std::make_unique<Context>(validation)), ctx(*ownedContext) {}
    explicit Renderer(Context &shared) : ctx(shared) {}
    bool hasPipeline() const { return active || !chain.empty(); }
    void resize(int w, int h) {
        if (w < 1 || h < 1 || w > 2048 || h > 2048)
            throw std::runtime_error("Preview size must be 1..2048");
        if (w == width && h == height)
            return;
        target =
            std::make_unique<Image>(ctx, w, h, VK_FORMAT_R32G32B32A32_SFLOAT,
                                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                                        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        depth = std::make_unique<Image>(ctx, w, h, VK_FORMAT_D32_SFLOAT,
                                        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, true);
        readback =
            std::make_unique<Buffer>(ctx, static_cast<VkDeviceSize>(w) * static_cast<VkDeviceSize>(h) * 16,
                                     VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        background =
            std::make_unique<Buffer>(ctx, static_cast<VkDeviceSize>(w) * static_cast<VkDeviceSize>(h) * 16,
                                     VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        width = w;
        height = h;
        history.reset();
    }
    void install(std::shared_ptr<const CompiledPassArtifact> a, const PreviewSettings &settings) {
        if (!a->compiled.success)
            return;
        resize(settings.width, settings.height);
        if (!a->passes.empty()) {
            std::vector<std::unique_ptr<Renderer>> candidates;
            for (const auto &pass : a->passes) {
                auto renderer = std::make_unique<Renderer>(ctx);
                renderer->install(pass, settings);
                candidates.push_back(std::move(renderer));
            }
            chain.swap(candidates);
            active.reset();
            return;
        }
        auto candidate = std::make_unique<ReflectedPipeline>(ctx, std::move(a), settings);
        active.swap(candidate);
        chain.clear();
    }
    PreviewFrame draw(const PreviewSettings &settings, Image *previous = nullptr) {
        if (!chain.empty()) {
            PreviewFrame selected;
            std::vector<double> timings;
            for (std::size_t i = 0; i < chain.size(); ++i) {
                auto pass = chain[i]->draw(settings, previous);
                previous = chain[i]->lastOutput;
                timings.push_back(pass.gpuMicroseconds);
                if (i == std::min(settings.inspectPass, chain.size() - 1))
                    selected = std::move(pass);
            }
            selected.passMicroseconds = std::move(timings);
            return selected;
        }
        if (!active)
            throw std::runtime_error("No valid shader pipeline");
        resize(settings.width, settings.height);
        active->update(settings);
        const bool sky = active->meshMode && settings.skybox;
        if (sky) {
            if (environmentPath != settings.environment) {
                environmentPixels =
                    settings.environment.empty() ? TexturePixels{} : loadTexture(settings.environment);
                environmentPath = settings.environment;
            }
            auto *pixels = static_cast<float *>(background->mapped);
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x) {
                    const auto offset = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                                         static_cast<std::size_t>(x)) *
                                        4;
                    float horizon = std::clamp(static_cast<float>(y) / static_cast<float>(height) +
                                                   static_cast<float>(settings.camera.pitch) * 0.25f,
                                               0.0f, 1.0f);
                    if (!environmentPixels.rgba.empty()) {
                        double u = static_cast<double>(x) / width + settings.camera.yaw / 6.28318530718;
                        u -= std::floor(u);
                        const int ix = std::clamp(static_cast<int>(u * environmentPixels.width), 0,
                                                  environmentPixels.width - 1);
                        const int iy = std::clamp(
                            static_cast<int>(horizon * static_cast<float>(environmentPixels.height)), 0,
                            environmentPixels.height - 1);
                        const auto source = (static_cast<std::size_t>(iy) *
                                                 static_cast<std::size_t>(environmentPixels.width) +
                                             static_cast<std::size_t>(ix)) *
                                            4;
                        for (std::size_t c = 0; c < 3; ++c)
                            pixels[offset + c] = environmentPixels.rgba[source + c];
                    } else {
                        pixels[offset] = 0.025f + 0.12f * (1 - horizon);
                        pixels[offset + 1] = 0.03f + 0.18f * (1 - horizon);
                        pixels[offset + 2] = 0.045f + 0.3f * (1 - horizon);
                    }
                    pixels[offset + 3] = 1;
                }
        }
        bool initializeHistory = false;
        if (settings.feedback && !previous) {
            if (!history) {
                history =
                    std::make_unique<Image>(ctx, width, height, VK_FORMAT_R32G32B32A32_SFLOAT,
                                            VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
                initializeHistory = true;
            }
            previous = history.get();
        }
        if (previous) {
            for (auto &resource : active->resources) {
                if (resource.reflection.kind != ResourceKind::SampledImage &&
                    resource.reflection.kind != ResourceKind::SeparateImage)
                    continue;
                // The first sampled image receives the previous pass/frame. Explicit
                // texture slots retain their source.
                if (settings.textures.contains(resource.reflection.name) &&
                    !settings.textures.at(resource.reflection.name).empty())
                    continue;
                VkDescriptorImageInfo image{active->sampler, previous->view,
                                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
                auto write = info<VkWriteDescriptorSet>(VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET);
                write.dstSet = active->sets[resource.reflection.descriptorSet];
                write.dstBinding = resource.reflection.binding;
                write.descriptorCount = 1;
                write.descriptorType = resource.type;
                write.pImageInfo = &image;
                vkUpdateDescriptorSets(ctx.device, 1, &write, 0, nullptr);
                break;
            }
        }
        ctx.begin();
        if (previous) {
            if (initializeHistory) {
                previous->transition(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
                VkClearColorValue zero{};
                VkImageSubresourceRange sub{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                vkCmdClearColorImage(ctx.command, previous->image, previous->layout, &zero, 1, &sub);
            }
            previous->transition(VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
        vkCmdResetQueryPool(ctx.command, ctx.queries, 0, 2);
        vkCmdWriteTimestamp(ctx.command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, ctx.queries, 0);
        const auto point = active->compute ? VK_PIPELINE_BIND_POINT_COMPUTE : VK_PIPELINE_BIND_POINT_GRAPHICS;
        vkCmdBindPipeline(ctx.command, point, active->pipeline);
        if (!active->sets.empty())
            vkCmdBindDescriptorSets(ctx.command, point, active->layout, 0,
                                    static_cast<std::uint32_t>(active->sets.size()), active->sets.data(), 0,
                                    nullptr);
        if (!active->pushData.empty())
            vkCmdPushConstants(ctx.command, active->layout, VK_SHADER_STAGE_ALL, 0,
                               static_cast<std::uint32_t>(active->pushData.size()), active->pushData.data());
        Image *output = target.get();
        if (active->compute) {
            for (auto &r : active->resources)
                for (auto &image : r.images)
                    if (r.reflection.kind == ResourceKind::StorageImage)
                        image->transition(VK_IMAGE_LAYOUT_GENERAL);
            auto group = active->artifact->compiled.reflection.entryPoints.front().workgroupSize;
            const auto x = settings.dispatch[0]
                               ? settings.dispatch[0]
                               : (static_cast<std::uint32_t>(width) + group[0] - 1) / group[0],
                       y = settings.dispatch[1]
                               ? settings.dispatch[1]
                               : (static_cast<std::uint32_t>(height) + group[1] - 1) / group[1];
            const auto z = settings.dispatch[2];
            if (x > ctx.properties.limits.maxComputeWorkGroupCount[0] ||
                y > ctx.properties.limits.maxComputeWorkGroupCount[1] ||
                z > ctx.properties.limits.maxComputeWorkGroupCount[2])
                throw std::runtime_error("Dispatch exceeds GPU limits");
            vkCmdDispatch(ctx.command, x, y, z);
            for (auto &r : active->resources)
                if (r.reflection.kind == ResourceKind::StorageImage && !r.images.empty()) {
                    output = r.images.front().get();
                    break;
                }
            if (output == target.get()) {
                target->transition(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
                VkClearColorValue zero{};
                VkImageSubresourceRange sub{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                vkCmdClearColorImage(ctx.command, target->image, target->layout, &zero, 1, &sub);
            }
        } else {
            if (sky) {
                target->transition(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
                VkBufferImageCopy copy{};
                copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
                copy.imageExtent = {static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), 1};
                vkCmdCopyBufferToImage(ctx.command, background->buffer, target->image, target->layout, 1,
                                       &copy);
            }
            target->transition(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            depth->transition(VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
            auto color = info<VkRenderingAttachmentInfo>(VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO);
            color.imageView = target->view;
            color.imageLayout = target->layout;
            color.loadOp = sky ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
            color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            color.clearValue.color = {{0.025f, 0.03f, 0.045f, 1}};
            auto d = info<VkRenderingAttachmentInfo>(VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO);
            d.imageView = depth->view;
            d.imageLayout = depth->layout;
            d.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            d.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            d.clearValue.depthStencil = {1, 0};
            auto rendering = info<VkRenderingInfo>(VK_STRUCTURE_TYPE_RENDERING_INFO);
            rendering.renderArea.extent = {static_cast<std::uint32_t>(width),
                                           static_cast<std::uint32_t>(height)};
            rendering.layerCount = 1;
            rendering.colorAttachmentCount = 1;
            rendering.pColorAttachments = &color;
            rendering.pDepthAttachment = &d;
            vkCmdBeginRendering(ctx.command, &rendering);
            VkViewport viewport{0, 0, static_cast<float>(width), static_cast<float>(height), 0, 1};
            VkRect2D scissor{{0, 0}, {static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)}};
            vkCmdSetViewport(ctx.command, 0, 1, &viewport);
            vkCmdSetScissor(ctx.command, 0, 1, &scissor);
            VkDeviceSize offset = 0;
            VkBuffer vb = active->vertices->buffer;
            vkCmdBindVertexBuffers(ctx.command, 0, 1, &vb, &offset);
            vkCmdDraw(ctx.command, static_cast<std::uint32_t>(active->vertexCount), 1, 0, 0);
            vkCmdEndRendering(ctx.command);
        }
        vkCmdWriteTimestamp(ctx.command, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, ctx.queries, 1);
        output->transition(VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), 1};
        vkCmdCopyImageToBuffer(ctx.command, output->image, output->layout, readback->buffer, 1, &copy);
        if (settings.feedback && history) {
            history->transition(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            VkImageCopy feedback{};
            feedback.srcSubresource = feedback.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            feedback.extent = copy.imageExtent;
            vkCmdCopyImage(ctx.command, output->image, output->layout, history->image, history->layout, 1,
                           &feedback);
        }
        lastOutput = output;
        auto barrier = info<VkMemoryBarrier>(VK_STRUCTURE_TYPE_MEMORY_BARRIER);
        barrier.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(ctx.command, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0,
                             1, &barrier, 0, nullptr, 0, nullptr);
        ctx.end();
        PreviewFrame frame;
        frame.width = width;
        frame.height = height;
        frame.revision = active->artifact->revision;
        frame.device = ctx.properties.deviceName;
        frame.rgba.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
        std::memcpy(frame.rgba.data(), readback->mapped, frame.rgba.size() * sizeof(float));
        for (const auto &r : active->resources)
            if (r.reflection.kind == ResourceKind::StorageBuffer && !r.buffers.empty()) {
                const auto count = std::min<std::size_t>(
                    1024, static_cast<std::size_t>(r.buffers.front()->size) / sizeof(float));
                frame.storageValues.resize(count);
                std::memcpy(frame.storageValues.data(), r.buffers.front()->mapped, count * sizeof(float));
                break;
            }
        std::array<std::uint64_t, 2> timestamps{};
        check(vkGetQueryPoolResults(ctx.device, ctx.queries, 0, 2, sizeof(timestamps), timestamps.data(),
                                    sizeof(std::uint64_t), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT),
              "GPU timestamps");
        frame.gpuMicroseconds =
            static_cast<double>(timestamps[1] - timestamps[0]) * ctx.properties.limits.timestampPeriod / 1000;
        frame.validationErrors = ctx.validationErrors;
        frame.validationEnabled = ctx.validation;
        return frame;
    }
};
} // namespace
PreviewFrame renderOffscreen(const CompiledPassArtifact &artifact, const PreviewSettings &settings,
                             bool validation) {
    Renderer renderer(validation);
    renderer.install(std::make_shared<CompiledPassArtifact>(artifact), settings);
    return renderer.draw(settings);
}
struct VulkanPreviewEngine::Impl {
    mutable std::mutex mutex;
    std::condition_variable_any cv;
    std::shared_ptr<const CompiledPassArtifact> pending, installed;
    std::shared_ptr<const PreviewFrame> frame;
    PreviewSettings settings;
    Upload upload;
    std::string state = "Starting Vulkan 1.3";
    bool validation;
    ShaderBuildQueue graphQueue;
    std::string graphSource;
    std::uint64_t serial = 0;
    PreviewSettings installedSettings;
    std::jthread worker;
    explicit Impl(bool v) : validation(v), worker([this](std::stop_token s) { run(s); }) {}
    void run(std::stop_token stop) {
        try {
            Renderer renderer(validation);
            {
                std::lock_guard lock(mutex);
                state = renderer.ctx.properties.deviceName;
            }
            while (!stop.stop_requested()) {
                PreviewSettings current;
                std::shared_ptr<const CompiledPassArtifact> candidate;
                {
                    std::unique_lock lock(mutex);
                    if (!renderer.hasPipeline() && !pending)
                        cv.wait(lock, stop, [&] { return static_cast<bool>(pending); });
                    if (stop.stop_requested())
                        break;
                    current = settings;
                    candidate = std::move(pending);
                }
                try {
                    bool recreate =
                        installed &&
                        (current.width != renderer.width || current.height != renderer.height ||
                         current.mode != installedSettings.mode || current.mesh != installedSettings.mesh ||
                         current.channel != installedSettings.channel);
                    if (candidate || recreate) {
                        auto next = candidate ? candidate : installed;
                        renderer.install(next, current);
                        installed = next;
                        installedSettings = current;
                        std::lock_guard lock(mutex);
                        state = renderer.ctx.properties.deviceName;
                    }
                    if (renderer.hasPipeline()) {
                        auto result = std::make_shared<PreviewFrame>(renderer.draw(current));
                        result->serial = ++serial;
                        std::lock_guard lock(mutex);
                        frame = std::move(result);
                    }
                } catch (const std::exception &e) {
                    std::lock_guard lock(mutex);
                    state = e.what();
                }
                std::unique_lock lock(mutex);
                cv.wait_for(lock, stop, std::chrono::milliseconds(16),
                            [&] { return static_cast<bool>(pending); });
            }
        } catch (const std::exception &e) {
            std::lock_guard lock(mutex);
            state = e.what();
        }
    }
    ~Impl() {
        worker.request_stop();
        cv.notify_all();
        worker.join();
    }
};
VulkanPreviewEngine::VulkanPreviewEngine(bool validation) : impl_(std::make_unique<Impl>(validation)) {}
VulkanPreviewEngine::~VulkanPreviewEngine() = default;
void VulkanPreviewEngine::submit(std::shared_ptr<const CompiledPassArtifact> artifact) {
    if (!artifact || !artifact->compiled.success)
        return;
    std::lock_guard lock(impl_->mutex);
    impl_->pending = std::move(artifact);
    impl_->cv.notify_all();
}
void VulkanPreviewEngine::configure(PreviewSettings settings) {
    std::lock_guard lock(impl_->mutex);
    impl_->settings = std::move(settings);
}
std::shared_ptr<const PreviewFrame> VulkanPreviewEngine::latest() const {
    std::lock_guard lock(impl_->mutex);
    return impl_->frame;
}
std::string VulkanPreviewEngine::status() const {
    std::lock_guard lock(impl_->mutex);
    return impl_->state;
}
void VulkanPreviewEngine::setUpload(Upload upload) { impl_->upload = std::move(upload); }
cyui::ImageData VulkanPreviewEngine::render(const CyNodalGraphShader::GeneratedShader &shader,
                                            const CyNodalGraphShader::UI::PreviewRequest &request) {
    if (shader.success && shader.source != impl_->graphSource) {
        impl_->graphSource = shader.source;
        BuildRequest r;
        r.source = shader.source;
        r.path = "graph.slang";
        impl_->graphQueue.submit(std::move(r));
    }
    if (auto artifact = impl_->graphQueue.poll())
        submit(std::make_shared<CompiledPassArtifact>(std::move(*artifact)));
    PreviewSettings s;
    s.width = std::clamp(request.width, 1, 2048);
    s.height = std::clamp(request.height, 1, 2048);
    s.camera = request.camera;
    s.parameters = request.parameters;
    s.mesh = request.mesh;
    s.mode =
        request.kind == CyNodalGraphShader::PreviewKind::Mesh3D ? PreviewMode::Mesh3D : PreviewMode::Frame2D;
    configure(std::move(s));
    cyui::ImageData result;
    auto frame = latest();
    if (frame) {
        result.width = frame->width;
        result.height = frame->height;
        if (impl_->upload) {
            auto pixels = frame->display();
            result.texture = impl_->upload(pixels, frame->width, frame->height);
        }
    }
    return result;
}
} // namespace CyShaderEditor
