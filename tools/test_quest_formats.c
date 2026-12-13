// Standalone Vulkan capability check. No game, OpenXR session or SDL activity needed.
// Build with an Android NDK arm64 compiler and -lvulkan (docs/BUILD-quest.md).
#include <stdio.h>
#include <vulkan/vulkan.h>

static unsigned checks, failures;

static void probe(VkPhysicalDevice gpu, VkFormat format, int cube, int depth) {
    // Match the optimal images in runtime/nvn/vulkan/textures.c, including
    // format reinterpretation, copy directions and renderable color formats.
    VkImageUsageFlags usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                              VK_IMAGE_USAGE_SAMPLED_BIT;
    VkImageCreateFlags flags = depth ? 0 : VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT;
    VkFormatProperties props;
    vkGetPhysicalDeviceFormatProperties(gpu, format, &props);
    if (depth) usage |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    else if (props.optimalTilingFeatures & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT)
        usage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    if (cube) flags |= VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;

    VkImageFormatProperties info = {0};
    VkResult r = vkGetPhysicalDeviceImageFormatProperties(gpu, format, VK_IMAGE_TYPE_2D,
                                                           VK_IMAGE_TILING_OPTIMAL, usage, flags, &info);
    if (r != VK_SUCCESS || info.maxArrayLayers < (cube ? 6u : 2u) || !(info.sampleCounts & VK_SAMPLE_COUNT_1_BIT) ||
        info.maxExtent.width < 2048 || info.maxExtent.height < 2048) {
        printf("unavailable format=%d flags=%#x usage=%#x result=%d extent=%ux%u layers=%u\n",
               format, flags, usage, r, info.maxExtent.width, info.maxExtent.height, info.maxArrayLayers);
        failures++;
    }
    checks++;
}

int main(void) {
    VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3};
    VkInstanceCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
    VkInstance instance;
    VkResult r = vkCreateInstance(&ci, NULL, &instance);
    if (r != VK_SUCCESS) {
        fprintf(stderr, "vkCreateInstance failed (%d)\n", r);
        return 2;
    }
    // The Quest has a single GPU. Report the driver so callers can compare
    // it with the app's log if an app-specific driver is in use.
    uint32_t n = 1;
    VkPhysicalDevice gpu;
    r = vkEnumeratePhysicalDevices(instance, &n, &gpu);
    if (r != VK_SUCCESS || n != 1) {
        fprintf(stderr, "expected one Vulkan device (result %d, count %u)\n", r, n);
        vkDestroyInstance(instance, NULL);
        return 2;
    }
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(gpu, &props);
    printf("gpu=%s driver=%#x\n", props.deviceName, props.driverVersion);
    const VkFormat colors[] = {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_B8G8R8A8_UNORM,
                               VK_FORMAT_B8G8R8A8_SRGB, VK_FORMAT_R16G16B16A16_SFLOAT};
    for (int cube = 0; cube <= 1; cube++) {
        for (int f = VK_FORMAT_BC1_RGB_UNORM_BLOCK; f <= VK_FORMAT_BC7_SRGB_BLOCK; f++)
            probe(gpu, (VkFormat)f, cube, 0);
        for (int f = VK_FORMAT_ASTC_4x4_UNORM_BLOCK; f <= VK_FORMAT_ASTC_12x12_SRGB_BLOCK; f++)
            probe(gpu, (VkFormat)f, cube, 0);
        for (size_t j = 0; j < sizeof colors / sizeof colors[0]; j++) probe(gpu, colors[j], cube, 0);
    }
    probe(gpu, VK_FORMAT_D16_UNORM, 0, 1);
    probe(gpu, VK_FORMAT_D32_SFLOAT, 0, 1);
    probe(gpu, VK_FORMAT_D24_UNORM_S8_UINT, 0, 1);
    probe(gpu, VK_FORMAT_D32_SFLOAT_S8_UINT, 0, 1);
    printf("format/usage queries=%u unavailable=%u\n", checks, failures);
    vkDestroyInstance(instance, NULL);
    return failures != 0;
}
