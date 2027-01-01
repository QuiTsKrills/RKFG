/* RKFG 0.8.9 · A MihawkGen saját jelenetének webes vezérlése.
 * Két eredeti kép között időarányosan számított kép jelenik meg.
 * Grown from the PS5 Vulkan Template starter (MIT, Copyright (C) 2026 Mihawk).
 *
 * Copyright (C) 2026 Mihawk
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "../../ps5/src/game.hpp"
#include "../../ps5/src/lsfg.hpp"
#include <unistd.h>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "vulkanexamplebase.h"
#include "VulkanglTFModel.h"

class VulkanExample : public VulkanExampleBase
{
public:
    rkfg::GameLink linkGame;
    int tab=1;
    double menuEpoch=-1;
    bool lastMenu=true,wasRemote=false;
    // A menü az aktuális kijelzőütemet követi. A profil csak a lámpára érvényes.
    bool isMenu()const{return tab!=3;}
    rkfg::Web web;
    int heavy=0,light=0;
    double nextScale=0;
    double retryAt=0;
    rkfg::Control control;
    double sampleStart=0;
    uint64_t baseCount=0,previousReal=0,previousGen=0;
    static constexpr float kStep=1.0f/120.0f;
	static constexpr uint32_t kRing = 2;
	static constexpr VkFormat kColorFormat = VK_FORMAT_R8G8B8A8_UNORM;
	static constexpr VkFormat kMotionFormat = VK_FORMAT_R16G16_SFLOAT;
	static constexpr VkFormat kDepthFormat = VK_FORMAT_D32_SFLOAT;

	struct Image {
		VkImage image{ VK_NULL_HANDLE };
		VkDeviceMemory memory{ VK_NULL_HANDLE };
		VkImageView view{ VK_NULL_HANDLE };
	};
	struct RingFrame {
		Image color;
		Image depth;
		Image motion;
	};
	std::array<RingFrame, kRing> ring;
	// Az utolsó köztes képet ismétléskor újra felhasználjuk.
	std::array<Image, 1> generated;

	vkglTF::Model model;

	struct SceneUniforms {
		glm::mat4 projection;
		glm::mat4 view;
		glm::mat4 model;
		glm::mat4 prevProjection;
		glm::mat4 prevView;
		glm::mat4 prevModel;
		glm::mat4 skyInverse;
		glm::mat4 prevSky;
		glm::vec4 lightDirection;
		glm::vec4 cameraPosition,jitter;
	};
	std::array<vks::Buffer, maxConcurrentFrames> sceneBuffers;

	VkSampler sampler{ VK_NULL_HANDLE };
	VkDescriptorSetLayout sceneSetLayout{ VK_NULL_HANDLE };
	VkPipelineLayout scenePipelineLayout{ VK_NULL_HANDLE };
	VkPipeline scenePipeline{ VK_NULL_HANDLE };
	VkPipeline environmentPipeline{ VK_NULL_HANDLE };
	std::array<VkDescriptorSet, maxConcurrentFrames> sceneSets{};

	VkDescriptorSetLayout compositeSetLayout{ VK_NULL_HANDLE };
	VkPipelineLayout compositePipelineLayout{ VK_NULL_HANDLE };
	VkPipeline compositePipeline{ VK_NULL_HANDLE };
	std::array<VkDescriptorSet, maxConcurrentFrames> compositeSets{};

	// Two timestamps per method per frame in flight, when the queue has them
	VkQueryPool timestamps{ VK_NULL_HANDLE };
	bool timed{ false };
	double timestampNs{ 0.0 };

	fg_context *framegen{ nullptr };
	VulkanExample() : VulkanExampleBase()
	{
		title = "RKFG 0.8.9";
		camera.type = Camera::CameraType::lookat;
		// Vulkan 1.3's dynamic rendering, as the starter; the base class's helpers
		// for the swapchain pass transition the stencil too
		apiVersion = VK_API_VERSION_1_3;
		useDynamicRendering = true;
		requiresStencil = true;
		deviceCreatepNextChain = &baseDynamicRenderingFeatures;
	}

	~VulkanExample()
	{
		if (!device) {
			return;
		}
		releaseAmd();lsfg.destroy();fg_context_destroy(framegen);
		for (VkPipeline pipeline : { scenePipeline, environmentPipeline, compositePipeline }) {
			vkDestroyPipeline(device, pipeline, nullptr);
		}
		for (VkPipelineLayout layout : { scenePipelineLayout, compositePipelineLayout }) {
			vkDestroyPipelineLayout(device, layout, nullptr);
		}
		for (VkDescriptorSetLayout layout : { sceneSetLayout, compositeSetLayout }) {
			vkDestroyDescriptorSetLayout(device, layout, nullptr);
		}
		vkDestroySampler(device, sampler, nullptr);
		vkDestroyQueryPool(device, timestamps, nullptr);
		for (auto &buffer : sceneBuffers) {
			buffer.destroy();
		}
		for (RingFrame &frame : ring) {
			destroyImage(frame.color);
			destroyImage(frame.depth);
			destroyImage(frame.motion);
		}
		for (Image &image : generated) {
			destroyImage(image);
		}
	}

	void getEnabledFeatures() override
	{
		enabledFeatures.shaderStorageImageWriteWithoutFormat=deviceFeatures.shaderStorageImageWriteWithoutFormat;
        enabledFeatures.shaderStorageImageReadWithoutFormat=deviceFeatures.shaderStorageImageReadWithoutFormat;
        enabledFeatures.shaderStorageImageExtendedFormats=deviceFeatures.shaderStorageImageExtendedFormats;
        if (deviceFeatures.samplerAnisotropy) {
			enabledFeatures.samplerAnisotropy = VK_TRUE;
		}
	}

	// --- Images -----------------------------------------------------------------

	void requireFormat(VkFormat format, VkFormatFeatureFlags features, const char *what)
	{
		VkFormatProperties properties;
		vkGetPhysicalDeviceFormatProperties(physicalDevice, format, &properties);
		if ((properties.optimalTilingFeatures & features) != features) {
			vks::tools::exitFatal(std::string("RKFG needs ") + what, -1);
		}
	}

	Image createImage(VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect,unsigned w=1920,unsigned h=1080)
	{
		Image result;
		const VkImageCreateInfo imageInfo{
			.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
			.imageType = VK_IMAGE_TYPE_2D,
			.format = format,
			.extent = { w, h, 1 },
			.mipLevels = 1,
			.arrayLayers = 1,
			.samples = VK_SAMPLE_COUNT_1_BIT,
			.tiling = VK_IMAGE_TILING_OPTIMAL,
			.usage = usage,
			.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
		};
		VK_CHECK_RESULT(vkCreateImage(device, &imageInfo, nullptr, &result.image));
		VkMemoryRequirements requirements;
		vkGetImageMemoryRequirements(device, result.image, &requirements);
		const VkMemoryAllocateInfo allocInfo{
			.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
			.allocationSize = requirements.size,
			.memoryTypeIndex = vulkanDevice->getMemoryType(requirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT),
		};
		VK_CHECK_RESULT(vkAllocateMemory(device, &allocInfo, nullptr, &result.memory));
		VK_CHECK_RESULT(vkBindImageMemory(device, result.image, result.memory, 0));
		const VkImageViewCreateInfo viewInfo{
			.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
			.image = result.image,
			.viewType = VK_IMAGE_VIEW_TYPE_2D,
			.format = format,
			.subresourceRange = { aspect, 0, 1, 0, 1 },
		};
		VK_CHECK_RESULT(vkCreateImageView(device, &viewInfo, nullptr, &result.view));
		return result;
	}

	void destroyImage(Image &image)
	{
		vkDestroyImageView(device, image.view, nullptr);
		vkDestroyImage(device, image.image, nullptr);
		vkFreeMemory(device, image.memory, nullptr);
		image = {};
	}

	static void imageBarrier(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect, VkImageLayout from,
		VkImageLayout to, VkPipelineStageFlags srcStage, VkAccessFlags srcAccess, VkPipelineStageFlags dstStage,
		VkAccessFlags dstAccess)
	{
		const VkImageMemoryBarrier barrier{
			.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
			.srcAccessMask = srcAccess,
			.dstAccessMask = dstAccess,
			.oldLayout = from,
			.newLayout = to,
			.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
			.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
			.image = image,
			.subresourceRange = { aspect, 0, 1, 0, 1 },
		};
		vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
	}

	void prepareImages()
	{
		requireFormat(kColorFormat, VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
			VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT, "RGBA8 as attachment, sampled and storage image");
		requireFormat(kMotionFormat, VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT,
			"RG16F as attachment and sampled image");
		requireFormat(kDepthFormat, VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT,
			"D32 as depth attachment and sampled image");
		for (RingFrame &frame : ring) {
			frame.color = createImage(kColorFormat, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
			frame.motion = createImage(kMotionFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
			frame.depth = createImage(kDepthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
		}
		for (Image &image : generated) {
			image = createImage(kColorFormat, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
		}
		// A kimenet kezdeti állapota a két generálás közötti állapottal azonos.
		VkCommandBuffer cmd = vulkanDevice->createCommandBuffer(VK_COMMAND_BUFFER_LEVEL_PRIMARY, true);
		const VkClearColorValue black{ { 0.0f, 0.0f, 0.0f, 1.0f } };
		const VkImageSubresourceRange range{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
		for (Image &image : generated) {
			imageBarrier(cmd, image.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
				VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
			vkCmdClearColorImage(cmd, image.image, VK_IMAGE_LAYOUT_GENERAL, &black, 1, &range);
			imageBarrier(cmd, image.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
				VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
		}
		vulkanDevice->flushCommandBuffer(cmd, queue, true);
	}

	// --- The scene ----------------------------------------------------------------

	void loadAssets()
	{
		// Khronos's Lantern (CC0), 1.6 tall and centred (ps5/ASSETS.md)
		const uint32_t glTFLoadingFlags = vkglTF::FileLoadingFlags::PreTransformVertices | vkglTF::FileLoadingFlags::FlipY;
		model.loadFromFile(getAssetPath() + "models/ps5/lantern/lantern_starter.gltf", vulkanDevice, queue, glTFLoadingFlags);
	}

	// Where the camera is at a step: it turns 24 degrees a second, nods and
	// moves in and out, so the background slides and the lantern's edges
	// uncover what was behind them
	void placeCamera(uint32_t at)
	{
        const float time = static_cast<float>(at)*kStep*control.speed/100.f;
        float pitch=-12.f,yaw=30.f,zoom=3.2f;
        switch(control.path){
            case 1:yaw+=time*42.f;break;
            case 2:pitch+=32.f*std::sin(time*1.6f);break;
            case 3:yaw+=time*20.f+float((int(time/3.f)%2)*145);break;
            default:
                pitch+=4.f*std::sin(time*1.7f);
                yaw+=24.f*time;zoom+=.35f*std::sin(time*.9f);
        }
        camera.setPosition(glm::vec3(0,0,-zoom));
        camera.setRotation(glm::vec3(pitch,yaw,0.f));
	}

	static glm::mat4 modelAt(uint32_t at)
	{
		return glm::rotate(glm::mat4(1.0f), 1.4f * static_cast<float>(at) * kStep, glm::vec3(0.0f, 1.0f, 0.0f));
	}

	void updateScene(uint32_t at)
	{
		SceneUniforms uniforms{};
		// Az előző eredeti kép távolsága 2, 3, 4 vagy 6 ütem.
        const uint32_t before=at>=(120u/unsigned(control.base))?at-(120u/unsigned(control.base)):0;
        placeCamera(before);
		uniforms.prevProjection = camera.matrices.perspective;
		uniforms.prevView = camera.matrices.view;
		uniforms.prevModel = modelAt(before);
		placeCamera(at);
		uniforms.projection = camera.matrices.perspective;
		uniforms.view = camera.matrices.view;
		uniforms.model = modelAt(at);
		// Directions at infinity move only with the view's rotation
		uniforms.skyInverse = glm::inverse(uniforms.projection * glm::mat4(glm::mat3(uniforms.view)));
		uniforms.prevSky = uniforms.prevProjection * glm::mat4(glm::mat3(uniforms.prevView));
		uniforms.lightDirection = glm::vec4(glm::normalize(glm::vec3(-0.45f, 0.75f, -0.5f)), 0.0f);
		uniforms.cameraPosition = glm::inverse(uniforms.view)[3];
		float jx,jy;rkJitter(amd,jx,jy);uniforms.jitter=glm::vec4(2*jx/rw,2*jy/rh,0,0);
        if(tab!=3){
            uniforms.jitter.z=2.f;
            uniforms.lightDirection.z=float(now_seconds()-menuEpoch);
        }
        memcpy(sceneBuffers[currentBuffer].mapped, &uniforms, sizeof(uniforms));
	}

	// --- Pipelines and descriptors -----------------------------------------------

	void prepareBuffers()
	{
		for (auto &buffer : sceneBuffers) {
			VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
				VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &buffer, sizeof(SceneUniforms)));
			VK_CHECK_RESULT(buffer.map());
		}
		// GPU time: only when the graphics queue's timestamps count
		const uint32_t validBits = vulkanDevice->queueFamilyProperties[vulkanDevice->queueFamilyIndices.graphics].timestampValidBits;
		if(validBits && validBits<64)mask=(uint64_t(1)<<validBits)-1;
        timed = validBits > 0 && vulkanDevice->properties.limits.timestampPeriod > 0;
		timestampNs = vulkanDevice->properties.limits.timestampPeriod;
		if (timed) {
			const VkQueryPoolCreateInfo queryInfo{
				.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
				.queryType = VK_QUERY_TYPE_TIMESTAMP,
				.queryCount = maxConcurrentFrames * 4,
			};
			if(vkCreateQueryPool(device,&queryInfo,nullptr,&timestamps)!=VK_SUCCESS){timed=false;timestamps=VK_NULL_HANDLE;}
		}
	}

	void setupDescriptors()
	{
		const uint32_t frames = maxConcurrentFrames;
		std::vector<VkDescriptorPoolSize> poolSizes = {
			vks::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, frames),
			vks::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, frames*4),
		};
		VkDescriptorPoolCreateInfo poolInfo = vks::initializers::descriptorPoolCreateInfo(poolSizes, frames * 2);
		VK_CHECK_RESULT(vkCreateDescriptorPool(device, &poolInfo, nullptr, &descriptorPool));

		// The scene: set 0 its uniforms; set 1 the model's texture (vkglTF's layout)
		std::vector<VkDescriptorSetLayoutBinding> bindings = {
			vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0),
		};
		VkDescriptorSetLayoutCreateInfo layoutInfo = vks::initializers::descriptorSetLayoutCreateInfo(bindings);
		VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, &sceneSetLayout));
		bindings = {
			vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 0),
            vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,1),
            vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,2),
            vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,VK_SHADER_STAGE_FRAGMENT_BIT,3),
		};
		layoutInfo = vks::initializers::descriptorSetLayoutCreateInfo(bindings);
		VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, &compositeSetLayout));

		for (uint32_t i = 0; i < frames; i++) {
			VkDescriptorSetAllocateInfo allocInfo = vks::initializers::descriptorSetAllocateInfo(descriptorPool, &sceneSetLayout, 1);
			VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &allocInfo, &sceneSets[i]));
			VkWriteDescriptorSet write = vks::initializers::writeDescriptorSet(sceneSets[i], VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 0, &sceneBuffers[i].descriptor);
			vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
			allocInfo = vks::initializers::descriptorSetAllocateInfo(descriptorPool, &compositeSetLayout, 1);
			VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &allocInfo, &compositeSets[i]));
		}

		VkSamplerCreateInfo samplerInfo = vks::initializers::samplerCreateInfo();
		samplerInfo.magFilter = VK_FILTER_LINEAR;
		samplerInfo.minFilter = VK_FILTER_LINEAR;
		samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		samplerInfo.maxLod = 0.0f;
		VK_CHECK_RESULT(vkCreateSampler(device, &samplerInfo, nullptr, &sampler));
	}

	void preparePipelines()
	{
		// The scene and its background: colour and motion, with depth
		const std::array<VkDescriptorSetLayout, 2> sceneLayouts = { sceneSetLayout, vkglTF::descriptorSetLayoutImage };
		VkPipelineLayoutCreateInfo layoutInfo = vks::initializers::pipelineLayoutCreateInfo(sceneLayouts.data(), 2);
		VK_CHECK_RESULT(vkCreatePipelineLayout(device, &layoutInfo, nullptr, &scenePipelineLayout));

		VkPipelineInputAssemblyStateCreateInfo inputAssembly = vks::initializers::pipelineInputAssemblyStateCreateInfo(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, 0, VK_FALSE);
		VkPipelineRasterizationStateCreateInfo rasterization = vks::initializers::pipelineRasterizationStateCreateInfo(VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE, VK_FRONT_FACE_COUNTER_CLOCKWISE, 0);
		const std::array<VkPipelineColorBlendAttachmentState, 2> blendAttachments = {
			vks::initializers::pipelineColorBlendAttachmentState(0xf, VK_FALSE),
			vks::initializers::pipelineColorBlendAttachmentState(0xf, VK_FALSE),
		};
		VkPipelineColorBlendStateCreateInfo colorBlend = vks::initializers::pipelineColorBlendStateCreateInfo(2, blendAttachments.data());
		VkPipelineDepthStencilStateCreateInfo depthStencil = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL);
		VkPipelineViewportStateCreateInfo viewportState = vks::initializers::pipelineViewportStateCreateInfo(1, 1, 0);
		VkPipelineMultisampleStateCreateInfo multisample = vks::initializers::pipelineMultisampleStateCreateInfo(VK_SAMPLE_COUNT_1_BIT, 0);
		std::vector<VkDynamicState> dynamicStates = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
		VkPipelineDynamicStateCreateInfo dynamicState = vks::initializers::pipelineDynamicStateCreateInfo(dynamicStates);
		const std::array<VkFormat, 2> offscreenFormats = { kColorFormat, kMotionFormat };
		VkPipelineRenderingCreateInfo offscreenRendering{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
			.colorAttachmentCount = 2,
			.pColorAttachmentFormats = offscreenFormats.data(),
			.depthAttachmentFormat = kDepthFormat,
		};
		std::array<VkPipelineShaderStageCreateInfo, 2> stages = {
			loadShader(getShadersPath() + "framegenlab/scene.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
			loadShader(getShadersPath() + "framegenlab/scene.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
		};
		VkGraphicsPipelineCreateInfo pipelineInfo{
			.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
			.pNext = &offscreenRendering,
			.stageCount = 2,
			.pStages = stages.data(),
			.pVertexInputState = vkglTF::Vertex::getPipelineVertexInputState({ vkglTF::VertexComponent::Position, vkglTF::VertexComponent::Normal, vkglTF::VertexComponent::UV }),
			.pInputAssemblyState = &inputAssembly,
			.pViewportState = &viewportState,
			.pRasterizationState = &rasterization,
			.pMultisampleState = &multisample,
			.pDepthStencilState = &depthStencil,
			.pColorBlendState = &colorBlend,
			.pDynamicState = &dynamicState,
			.layout = scenePipelineLayout,
		};
		VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pipelineInfo, nullptr, &scenePipeline));

		// The background: one full-screen triangle, drawn first, writing no depth
		VkPipelineVertexInputStateCreateInfo noVertices = vks::initializers::pipelineVertexInputStateCreateInfo();
		depthStencil = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_FALSE, VK_FALSE, VK_COMPARE_OP_ALWAYS);
		stages = {
			loadShader(getShadersPath() + "framegenlab/fullscreen.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
			loadShader(getShadersPath() + "framegenlab/environment.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
		};
		pipelineInfo.pVertexInputState = &noVertices;
		VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pipelineInfo, nullptr, &environmentPipeline));

		// The composite: into the swapchain image, through the base class's pass
		layoutInfo = vks::initializers::pipelineLayoutCreateInfo(&compositeSetLayout, 1);
        const VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,6*sizeof(float)};
        layoutInfo.pushConstantRangeCount=1;layoutInfo.pPushConstantRanges=&range;
		VK_CHECK_RESULT(vkCreatePipelineLayout(device, &layoutInfo, nullptr, &compositePipelineLayout));
		VkPipelineRenderingCreateInfo swapchainRendering{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
			.colorAttachmentCount = 1,
			.pColorAttachmentFormats = &swapChain.colorFormat,
			.depthAttachmentFormat = depthFormat,
			.stencilAttachmentFormat = depthFormat,
		};
		colorBlend = vks::initializers::pipelineColorBlendStateCreateInfo(1, blendAttachments.data());
		stages[0]=loadShader(getShadersPath()+"framegenlab/composite.vert.spv",VK_SHADER_STAGE_VERTEX_BIT);
        stages[1] = loadShader(getShadersPath() + "framegenlab/composite.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT);
		pipelineInfo.pNext = &swapchainRendering;
		pipelineInfo.layout = compositePipelineLayout;
		VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pipelineInfo, nullptr, &compositePipeline));

	}


    bool pairReady=false; // Reuse only within the same pair of source frames.
    std::vector<char> weights;
    std::array<bool,maxConcurrentFrames> measured{};
    uint64_t previousOut=0,mask=~uint64_t(0);
    // A modellt csak egyszer olvassuk be. Új méretre csak sikeres
    // létrehozás után vált a motor, hiba esetén a régi megmarad.
    void resizeNetwork(){
        if(weights.empty()||control.failed)return;
        if(control.available && control.work==control.desired())return;
        VK_CHECK_RESULT(vkDeviceWaitIdle(device));
        measured.fill(false);
        char why[256]={};
        if(fg_context_load_network(framegen,control.desired(),&control.bytes,
                weights.data(),weights.size(),why,sizeof why)!=VK_SUCCESS){
            control.failed=true;say("RKFG: %s",why);return;
        }
        pairReady=false;control.available=true;control.work=control.desired();control.resetMeter();
    }
    RkAmd* amd=nullptr;
    unsigned rw=1920,rh=1080;
    RingFrame small{};
    int activeScale=0;
    bool activeFG=false;
    void releaseAmd(){
        rkDestroy(amd);amd=nullptr;
        if(small.color.image){destroyImage(small.color);destroyImage(small.depth);destroyImage(small.motion);}
    }
    void amdFailure(){
        control.amdError=true;control.mode=rkfg::Mode::off;control.setGenerator(0);
        control.upscale=0;control.oldRate=0;control.lastFG=false;control.resetMeter();
    }
    // A skálázó önállóan, illetve mindkét generátor előtt is használható.
    void configureAmd(){
        int desiredScale=isMenu()?0:control.upscale;
        bool desiredFG=!isMenu()&&control.fsr;
        if(desiredScale==activeScale&&desiredFG==activeFG)return;
        VK_CHECK_RESULT(vkDeviceWaitIdle(device));
        releaseAmd();control.oldRate=0;control.resetMeter();measured.fill(false);
        activeScale=desiredScale;activeFG=desiredFG;
        const unsigned widths[]={1920,1280,1129,960}, heights[]={1080,720,635,540};
        rw=widths[activeScale];rh=heights[activeScale];
        if(!activeFG&&!activeScale)return;
        if(enabledFeatures.shaderStorageImageReadWithoutFormat&&enabledFeatures.shaderStorageImageWriteWithoutFormat&&
           enabledFeatures.shaderStorageImageExtendedFormats)
            amd=rkCreate(device,physicalDevice,rw,rh,activeFG);
        if(!amd){amdFailure();activeFG=false;activeScale=0;rw=1920;rh=1080;return;}
        control.amdError=false;
        if(activeScale){
            const auto flags=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
            small.color=createImage(kColorFormat,flags,VK_IMAGE_ASPECT_COLOR_BIT,rw,rh);
            small.motion=createImage(kMotionFormat,flags,VK_IMAGE_ASPECT_COLOR_BIT,rw,rh);
            small.depth=createImage(kDepthFormat,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_DEPTH_BIT,rw,rh);
        }
    }
    bool processAmd(VkCommandBuffer cmd,RingFrame& in,unsigned slot,bool reset){
        // A külső kimeneteket GENERAL állapotban adjuk át a FidelityFX-nek.
        auto transition=[&](VkImage img,bool begin){
            imageBarrier(cmd,img,VK_IMAGE_ASPECT_COLOR_BIT,
                begin?VK_IMAGE_LAYOUT_UNDEFINED:VK_IMAGE_LAYOUT_GENERAL,
                begin?VK_IMAGE_LAYOUT_GENERAL:VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,begin?0:VK_ACCESS_MEMORY_WRITE_BIT,
                VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,begin?(VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_MEMORY_READ_BIT):VK_ACCESS_SHADER_READ_BIT);
        };
        auto up=ring[slot].color.image,mid=generated[0].image;
        if(activeScale)transition(up,true);
        if(activeFG)transition(mid,true);
        bool ok=rkFrame(amd,cmd,in.color.image,in.depth.image,in.motion.image,up,mid,1000.f/control.base,reset);
        if(activeScale)transition(up,false);
        if(activeFG)transition(mid,false);
        return ok;
    }
    rkfg::Lsfg lsfg; // with the user's own file
    // Loaded when it is first chosen: the shaders take the driver a few seconds.
    void configureLsfg(){
        const bool want=!isMenu()&&control.lsfg&&control.mode!=rkfg::Mode::off;
        if(!want){lsfg.lost();control.lsfgReady=lsfg.ready();control.lsfgFailed=false;return;}
        if(lsfg.ready()||control.lsfgFailed)return;
        VK_CHECK_RESULT(vkDeviceWaitIdle(device));
        const VkImageView views[2]={ring[0].color.view,ring[1].color.view};
        control.lsfgReady=lsfg.load(device,physicalDevice,"/data/rkfg/lsfg/lsfg4.bin",1920,1080,views,generated[0].view);
        control.lsfgFailed=!control.lsfgReady;measured.fill(false);control.oldRate=0;control.resetMeter();
        say("RKFG: LSFG 4 %s",control.lsfgReady?"loaded":"file not usable");
    }
    void generatedLayout(VkCommandBuffer cmd,bool begin){
        imageBarrier(cmd,generated[0].image,VK_IMAGE_ASPECT_COLOR_BIT,begin?VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:VK_IMAGE_LAYOUT_GENERAL,begin?VK_IMAGE_LAYOUT_GENERAL:VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            begin?VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT:VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,begin?VK_ACCESS_SHADER_READ_BIT:VK_ACCESS_SHADER_WRITE_BIT,
            begin?VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT:VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,begin?VK_ACCESS_SHADER_WRITE_BIT:VK_ACCESS_SHADER_READ_BIT);
    }
    std::array<bool,maxConcurrentFrames> frameTimed{};
    double waitSum=0,busyMs=0,lastCpu=-1;
    unsigned waitCount=0;
    unsigned busyCount=0;
    void monitor(double elapsed){
        control.refreshLow();
        control.waitMs=waitCount?waitSum/waitCount:-1;
        waitSum=0;waitCount=0;
        control.gpuMs=busyCount?busyMs/busyCount:-1;
        control.gpu=busyCount?std::min(100.,busyMs/(elapsed*10)):-1;
        busyMs=0;busyCount=0;
        struct ps5_heap_stats heap{};ps5_heap_stats(&heap);
        control.ram=heap.mapped_bytes/1048576.;control.peak=heap.peak_bytes/1048576.;
        const double seconds=control.cpuSource?cpuTime(control.cpuSource):-1;
        const auto submissions=control.frames-baseCount;
        control.cpu=control.cpuMs=-1;
        if(lastCpu>=0&&seconds>lastCpu&&submissions){
            control.cpu=100*(seconds-lastCpu)/elapsed;
            control.cpuMs=1000*(seconds-lastCpu)/submissions;
        }
        lastCpu=seconds;
        control.paceMs=submissions?sleepTotalMs/submissions:-1;
        sleepTotalMs=0;
    }
    double sleepTotalMs=0;
    static double cpuTime(int source){
        struct timespec ts{};
        if(clock_gettime(source==1?CLOCK_PROCESS_CPUTIME_ID:CLOCK_THREAD_CPUTIME_ID,&ts)!=0)return -1;
        return ts.tv_sec+ts.tv_nsec*1e-9;
    }
    void checkCpuClock(){
        const double p=cpuTime(1),t=cpuTime(2),start=now_seconds();
        sceKernelUsleep(24000);
        const double elapsed=now_seconds()-start;
        const double p2=cpuTime(1),t2=cpuTime(2);
        control.cpuSource=rkfg::idleClockOK(p,p2,elapsed)?1:rkfg::idleClockOK(t,t2,elapsed)?2:0;
        lastCpu=control.cpuSource?cpuTime(control.cpuSource):-1;
        say("RKFG CPU clock source %d",control.cpuSource);
    }
    // A kijelző kitartja az utolsó képet. Még nincs lefoglalt swapchain-kép,
    // a vezérlőt pedig csak ébresztés után kérdezzük le.
    void paceBeforeInput() override{
        if(!prepared||isMenu())return;
        const double start=now_seconds();
        double now=start;
        for(int attempt=0;attempt<3;++attempt){
            unsigned us=control.sleepUs(now);
            if(!us)break;
            if(sceKernelUsleep(us)!=0)break;
            now=now_seconds();
        }
        sleepTotalMs+=(now-start)*1000.;
    }
    void readTiming(){
        if(timed&&frameTimed[currentBuffer]){
            uint64_t q[2]{};
            if(vkGetQueryPoolResults(device,timestamps,2*(maxConcurrentFrames+currentBuffer),2,sizeof q,q,sizeof(uint64_t),VK_QUERY_RESULT_64_BIT)==VK_SUCCESS){
                busyMs+=double((q[1]-q[0])&mask)*timestampNs/1e6;++busyCount;
            }
        }
        if(!timed||!measured[currentBuffer])return;
        measured[currentBuffer]=false;
        // A prepareFrame már megvárta az adott parancspuffer kerítését.
        uint64_t ticks[2]{};
        if(vkGetQueryPoolResults(device,timestamps,currentBuffer*2,2,sizeof ticks,ticks,
             sizeof(uint64_t),VK_QUERY_RESULT_64_BIT)==VK_SUCCESS && control.rate()>control.base)
            control.measure(double((ticks[1]-ticks[0])&mask)*timestampNs/1e6);
    }
	void prepareGenerator()
	{
		const fg_create_info info{
			.device = device,
			.physical_device = physicalDevice,
			.width = 1920,
			.height = 1080,
			.slots = 1, // Single ordered GPU queue, shared network scratch images.
			.output_format = kColorFormat,
		};
		char error[256] = "";
		if (fg_context_create(&info, &framegen, error, sizeof(error)) != VK_SUCCESS) {
			vks::tools::exitFatal(error, -1);
		}
		std::ifstream file(getAssetPath()+"framegen/network.fgw",std::ios::binary);
        weights.assign(std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>());
        resizeNetwork();
        
        retryAt=now_seconds()+3;
        control.online=control.direct=true;
        control.appTitle="PPSA99317";
        checkCpuClock();
        sampleStart=now_seconds();
    }

	void prepare() override
	{
		VulkanExampleBase::prepare();
		camera.setPerspective(50.0f, (float)1920 / (float)1080, 0.05f, 64.0f);
		loadAssets();
		prepareImages();
		prepareBuffers();
		setupDescriptors();
		preparePipelines();
		prepareGenerator();
		say("RKFG: %ux%u, neural=%d, web=%d",width,height,int(control.available),int(web.active()));
		prepared = true;
	}

	void renderScene(VkCommandBuffer cmd, const RingFrame &frame)
	{
		// Csak az előző olvasások után írjuk felül a képet.
		const VkPipelineStageFlags readers = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
		for (VkImage image : { frame.color.image, frame.motion.image }) {
			imageBarrier(cmd, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
				readers, 0, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
		}
		imageBarrier(cmd, frame.depth.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
			readers, 0, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
			VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);

		std::array<VkRenderingAttachmentInfo, 2> colors{};
		const std::array<VkImageView, 2> colorViews = { frame.color.view, frame.motion.view };
		for (uint32_t i = 0; i < 2; i++) {
			colors[i] = {
				.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
				.imageView = colorViews[i],
				.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
				.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
				.storeOp = VK_ATTACHMENT_STORE_OP_STORE,
				.clearValue = { .color = { { 0.0f, 0.0f, 0.0f, 1.0f } } },
			};
		}
		const VkRenderingAttachmentInfo depth{
			.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
			.imageView = frame.depth.view,
			.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
			.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
			.storeOp = VK_ATTACHMENT_STORE_OP_STORE,
			.clearValue = { .depthStencil = { 1.0f, 0 } },
		};
		const VkRenderingInfo renderingInfo{
			.sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
			.renderArea = { { 0, 0 }, { rw, rh } },
			.layerCount = 1,
			.colorAttachmentCount = 2,
			.pColorAttachments = colors.data(),
			.pDepthAttachment = &depth,
		};
		vkCmdBeginRendering(cmd, &renderingInfo);
		VkViewport viewport = vks::initializers::viewport((float)rw, (float)rh, 0.0f, 1.0f);
		vkCmdSetViewport(cmd, 0, 1, &viewport);
		VkRect2D scissor = vks::initializers::rect2D(rw, rh, 0, 0);
		vkCmdSetScissor(cmd, 0, 1, &scissor);
		vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, scenePipelineLayout, 0, 1, &sceneSets[currentBuffer], 0, nullptr);
		vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, environmentPipeline);
		vkCmdDraw(cmd, 3, 1, 0, 0);
		vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, scenePipeline);
		if(tab==3)model.draw(cmd, vkglTF::RenderFlags::BindImages, scenePipelineLayout);
		vkCmdEndRendering(cmd);

		// The frame is done: sampled from now on, by compute and fragment shaders
		const VkPipelineStageFlags samplers = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
		for (VkImage image : { frame.color.image, frame.motion.image }) {
			imageBarrier(cmd, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
				VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, samplers, VK_ACCESS_SHADER_READ_BIT);
		}
		imageBarrier(cmd, frame.depth.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
			VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, samplers, VK_ACCESS_SHADER_READ_BIT);
	}

    // A compute parancs csak aktív FG módban kerül a GPU sorába.
    VkImageView between(VkCommandBuffer cmd, const RingFrame& a,const RingFrame& b,float fraction){

        const auto method=FG_METHOD_NEURAL;
        const fg_frame_pair pair{.prev_color=a.color.view,.next_color=b.color.view,.t=fraction,.reuse_inputs=uint32_t(pairReady)};
        auto& dst=generated[0];
        imageBarrier(cmd,dst.image,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_IMAGE_LAYOUT_GENERAL,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_ACCESS_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_WRITE_BIT);
        fg_record_generate(framegen,cmd,0,method,&pair,dst.view);
        pairReady=true;
        imageBarrier(cmd,dst.image,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_GENERAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_ACCESS_SHADER_WRITE_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_ACCESS_SHADER_READ_BIT);

        return dst.view;
    }

    // A tesztjelenet szándékos ugrásait a mintavételezés mellett is felismerjük.
    float lastFraction=0;
    int cameraShot[2]={};
    int shot() const{
        return control.path==3?1+int(uint64_t(control.sceneTime)*control.speed/36000):0;
    }
    void composite(VkCommandBuffer cmd,VkImageView picture){
        const auto set=compositeSets[currentBuffer];
        // A második képet csak az első elkészítése után olvashatja a shader.
        const auto src=amd&&control.amdError?picture:ring[control.index].color.view;
        const VkImageView views[4]={picture,src,control.lastFG?ring[1-control.index].color.view:src,
            activeScale?small.motion.view:ring[control.lastFG?1-control.index:control.index].motion.view};
        VkDescriptorImageInfo infos[4]{};
        VkWriteDescriptorSet writes[4]{};
        for(uint32_t i=0;i<4;i++){
            infos[i]={sampler,views[i],VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            writes[i]=vks::initializers::writeDescriptorSet(set,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,i,&infos[i]);
        }
        vkUpdateDescriptorSets(device,4,writes,0,nullptr);
        float detect=control.cut?(cameraShot[0]!=cameraShot[1]?2.f:1.f):0.f;
        float values[]={lastFraction,control.sharp*.01f,control.guard*.01f,0.f,detect,float(control.dynamic)};
        if(isMenu())std::fill_n(values,6,0.f);
        vkCmdPushConstants(cmd,compositePipelineLayout,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(values),values);
		// The base class's pass clears the swapchain image and the depth buffer
		beginDynamicRendering(cmd);
		VkViewport viewport = vks::initializers::viewport((float)width, (float)height, 0.0f, 1.0f);
		vkCmdSetViewport(cmd, 0, 1, &viewport);
		VkRect2D scissor = vks::initializers::rect2D(width, height, 0, 0);
		vkCmdSetScissor(cmd, 0, 1, &scissor);
		vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, compositePipeline);
		vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, compositePipelineLayout, 0, 1, &set, 0, nullptr);
		vkCmdDraw(cmd, 3, 1, 0, 0);
		drawUI(cmd);
		endDynamicRendering(cmd);
	}

    void render() override {
        if(!prepared)return;
        // Ha később áll fel a hálózat, nem kell bezárni a demót.
        if(!linkGame.connected&&!web.active()&&now_seconds()>=retryAt){
            web.start();retryAt=now_seconds()+5;
        }
        const int beforeRate=control.rate();
        const int beforeGenerator=control.generator();
        web.tick(control,now_seconds());
        if(control.rate()!=beforeRate || beforeGenerator!=control.generator())measured.fill(false);
        rkPort=linkGame.connected&&linkGame.webPort?int(linkGame.webPort):(web.active()?web.port():0);
        if(menuEpoch<0)menuEpoch=now_seconds();
        if(linkGame.remoteTest&&!wasRemote){tab=3;control.oldRate=0;}
        if(!linkGame.connected&&control.bench==1)tab=3;
        wasRemote=linkGame.remoteTest;
        control.menu=isMenu();
        if(lastMenu!=control.menu){
            lastMenu=control.menu;
            control.oldRate=0;control.phase=0;control.ahead=control.lastFG=false;
            control.previous=-1;control.samples=0;control.lowFps=-1;
            control.fps=control.realFps=control.genFps=control.outFps=0;
            lastFraction=0;control.resetMeter();measured.fill(false);frameTimed.fill(false);
            sampleStart=now_seconds();baseCount=control.frames;
            previousOut=control.shown;previousReal=control.originals;previousGen=control.generated;
            waitSum=busyMs=sleepTotalMs=0;waitCount=busyCount=0;
            if(control.cpuSource)lastCpu=cpuTime(control.cpuSource);
        }
        // A két puffer továbbra is átfedésben dolgozhat. Az előző beküldést
        // nem várjuk be külön. Csak a már szükséges várakozásokat mérjük.
        control.lowActive=lateInput;
        VulkanExampleBase::prepareFrame();
        waitSum+=bufferWaitMs;++waitCount;
        configureAmd();configureLsfg();control.applied=activeScale;
        VkCommandBuffer cmd=drawCmdBuffers[currentBuffer];
        auto begin=vks::initializers::commandBufferBeginInfo();
        VK_CHECK_RESULT(vkBeginCommandBuffer(cmd,&begin));
        // A prepareFrame már megvárta az ehhez a slothoz tartozó fence-t.
        readTiming();
        const unsigned first=2*(maxConcurrentFrames+currentBuffer);
        if(timed){
            vkCmdResetQueryPool(cmd,timestamps,first,2);
            vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,timestamps,first);
        }
        if(!isMenu()&&control.neural())resizeNetwork();
        bool reset=control.oldBase!=control.base||control.oldRate!=control.rate();
        rkfg::Control::Plan plan;
        if(isMenu()){
            // Minden menükép valódi, natív kép. Nincs FPS-zár és interpoláció.
            ++control.frames;++control.originals;++control.shown;
            control.index^=1;control.lastFG=false;
            plan={true,control.index,0.f,true};
        }else plan=control.next(now_seconds());
        if(plan.fresh)lastFraction=plan.t;
        if(plan.draw){
            pairReady=false;
            cameraShot[plan.slot]=shot();
            updateScene(control.sceneTime);
            auto& input=activeScale?small:ring[plan.slot];
            renderScene(cmd,input);
            if(amd){
                bool measure=timed&&activeFG&&plan.t>0;
                if(measure){
                    vkCmdResetQueryPool(cmd,timestamps,currentBuffer*2,2);
                    vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,timestamps,currentBuffer*2);
                    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,nullptr,0,nullptr,0,nullptr);
                }
                if(!processAmd(cmd,input,plan.slot,reset||cameraShot[0]!=cameraShot[1])){
                    if(plan.t>0)--control.generated;
                    amdFailure();plan.t=lastFraction=0;
                }
                if(measure){
                    vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,timestamps,currentBuffer*2+1);
                    measured[currentBuffer]=true;
                }
            }
        }
        const bool ownFG=!isMenu()&&control.lsfg&&lsfg.ready();
        if(ownFG&&(plan.draw||plan.t>0)&&timed){
            vkCmdResetQueryPool(cmd,timestamps,currentBuffer*2,2);
            vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,timestamps,currentBuffer*2);
            vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,nullptr,0,nullptr,0,nullptr);
        }
        if(ownFG&&plan.draw)lsfg.drawn(cmd,plan.slot);
        VkImageView view=ring[control.index].color.view;
        // Az ismert vágásnál nincs értelme elindítani a drága számítást.
        // Az előző eredeti kitartása ismétlésként szerepel a statisztikában.
        if(plan.t>0 && control.cut && cameraShot[0]!=cameraShot[1]){
            --control.generated;--control.shown;
            plan.t=lastFraction=0;plan.fresh=false;control.lastFG=false;
        }
        if(plan.t>0&&activeFG)view=generated[0].view;
        else if(plan.t>0&&control.lsfg){
            if(ownFG&&lsfg.able()){generatedLayout(cmd,true);lsfg.added(cmd,int(currentBuffer),plan.t);generatedLayout(cmd,false);view=generated[0].view;}
        }
        else if(plan.t>0){
            if(timed){
                vkCmdResetQueryPool(cmd,timestamps,currentBuffer*2,2);
                vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,timestamps,currentBuffer*2);
                // A compute csak a kezdő időbélyeg után futhat.
                vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,nullptr,0,nullptr,0,nullptr);
            }
            view=between(cmd,ring[control.index],ring[1-control.index],plan.t);
            if(timed){
                vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,timestamps,currentBuffer*2+1);
                measured[currentBuffer]=true;
            }
        }else if(!plan.fresh && control.lastFG)view=generated[0].view;
        if(ownFG&&(plan.draw||plan.t>0)&&timed){
            vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,timestamps,currentBuffer*2+1);
            measured[currentBuffer]=true;
        }
        if(amd&&control.amdError)view=activeScale?small.color.view:ring[plan.slot].color.view;
        // Csak a ténylegesen kiválasztott köztes textúrát számoljuk.
        const bool sentFG=plan.fresh&&plan.t>0&&view==generated[0].view;
        if(plan.t>0&&!sentFG&&plan.fresh){--control.generated;--control.shown;plan.fresh=false;}
        composite(cmd,view);
        if(timed){vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,timestamps,first+1);frameTimed[currentBuffer]=true;}
        VK_CHECK_RESULT(vkEndCommandBuffer(cmd));
        VulkanExampleBase::submitFrame();

        const double now=now_seconds();
        control.sample(now,plan.fresh);
        if(plan.fresh)linkGame.frame(control,now,sentFG,plan.draw);
        if(now-sampleStart>=1.0){
            monitor(now-sampleStart);
            if(!linkGame.connected&&control.aq&&activeScale&&control.gpuMs>0&&control.bench!=1&&now>=nextScale){
                const double load=control.gpuMs*control.rate()/1000.;
                heavy=load>.94?heavy+1:0;light=load<.68?light+1:0;
                if((heavy>=2&&activeScale<3)||(light>=5&&activeScale>1)){
                    control.upscale=activeScale+(heavy>=2?1:-1);
                    nextScale=now+3;heavy=light=0;
                }
            }else heavy=light=0;
            control.fps=int(double(control.frames-baseCount)/(now-sampleStart)+0.5);
            control.realFps=int(double(control.originals-previousReal)/(now-sampleStart)+0.5);
            control.genFps=int(double(control.generated-previousGen)/(now-sampleStart)+0.5);
            control.outFps=int(double(control.shown-previousOut)/(now-sampleStart)+0.5);
            control.tuneProcessing(now);
            previousOut=control.shown;
            previousReal=control.originals;previousGen=control.generated;
            sampleStart=now;baseCount=control.frames;
        }
    }

    bool wantsLateInput() const override {return prepared && !isMenu() && control.low;}
    void OnUpdateUIOverlay(vks::UIOverlay*) override{
        const ImVec4 mint(.545f,.976f,.769f,1);
        auto button=[&](const char* text,bool active){
            if(active){
                ImGui::PushStyleColor(ImGuiCol_Button,mint);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered,mint);
                ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(.05f,.09f,.08f,1));
            }
            bool hit=ImGui::Button(text);
            if(active)ImGui::PopStyleColor(3);
            return hit;
        };
        auto& c=control;
        static const struct{const char* name;int tab;}tabs[]={{"Frame Gen",1},{"Upscaling",2},{"Display",5},{"Benchmark",3},{"Overlay",4}};
        for(const auto& t:tabs){
            const int i=t.tab;if(i>1)ImGui::SameLine();
            if(button(t.name,tab==i)&&tab!=i){
                tab=i;c.oldBase=-1;
                if(i!=3&&c.bench==1)c.bench=0;
            }
        }
        ImGui::Separator();
        if(tab==4){
            ImGui::TextUnformatted("Overlay above games");
            if(button("OFF",!c.ovlOn))c.ovlOn=false;
            ImGui::SameLine();if(button("ON",c.ovlOn))c.ovlOn=true;
            if(!linkGame.connected)ImGui::TextDisabled("Start the RKFG controller to use the overlay");
            else ImGui::TextDisabled("Position, size and readings: web page, Dashboard");
            return;
        }
        if(c.bench==1){
            if(ImGui::Button("Stop benchmark"))c.bench=0;
            ImGui::SameLine();ImGui::Text("%d s left",c.left);
            return;
        }
        auto options=[&](const char* label,int& setting,const std::vector<int>& list,const char* none="Auto"){
            ImGui::PushID(label);ImGui::TextUnformatted(label);
            for(int n:list){
                ImGui::SameLine();
                if(button(n?std::to_string(n).c_str():none,setting==n))setting=n;
            }
            ImGui::PopID();
        };
        using M=rkfg::Mode;
        const auto old=c.mode;const int base=c.base,goal=c.target;const int generator=c.generator();
        if(tab==1){
        if(button("OFF",c.mode==M::off)){c.mode=M::off;c.setGenerator(0);}
        if(c.available){
            ImGui::SameLine();
            if(button("MihawkGen",!c.generator()&&c.mode!=M::off)){c.setGenerator(0);if(c.mode==M::off)c.mode=M::fixed;}
        }
        ImGui::SameLine();if(button("FSR 3.1",c.fsr)){c.setGenerator(1);if(c.mode==M::off)c.mode=M::fixed;}
        static unsigned looked=0;if(looked++%60==0)c.ownLsfg=access("/data/rkfg/lsfg/lsfg4.bin",R_OK)==0;
        if(c.ownLsfg||c.lsfg){ImGui::SameLine();if(button("LSFG 4",c.lsfg)){c.setGenerator(2);c.lsfgFailed=false;if(c.mode==M::off)c.mode=M::fixed;}}
        if(c.mode!=M::off){
            if(button("FIXED",c.mode==M::fixed))c.mode=M::fixed;
            ImGui::SameLine();if(button("ADAPTIVE",c.mode==M::adaptive))c.mode=M::adaptive;
        }
        if(c.mode!=M::off){
            const char* many[2][3]={{"2x","3x","4x"},{"60 FPS","90 FPS","120 FPS"}};
            for(int i=0;i<3;i++){if(i)ImGui::SameLine();if(button(many[c.mode==M::adaptive][i],c.target==60+30*i))c.target=60+30*i;}
        }
        if(c.mode!=M::off)ImGui::TextDisabled(c.lsfg&&c.lsfgFailed?"The LSFG file is for an older version":"Also on in games, from their next start");
        }
        if(tab==2){
        const char* scales[]={"Off","Quality","Balanced","Performance"};
        ImGui::PushID("scale");ImGui::TextUnformatted("FSR upscale");
        for(int i=0;i<4;i++){ImGui::SameLine();if(button(scales[i],c.upscale==i)){c.upscale=i;c.aq=0;}}
        ImGui::PopID();
        if(button("Adaptive quality",c.aq)){c.aq^=1;if(c.aq&&!c.upscale)c.upscale=1;}
        if(button("Dynamic sharpness",c.dynamic))c.dynamic^=1;
        ImGui::SliderInt("Sharp",&c.sharp,0,100);
        return;
        }
        if(tab==5){
            const int q=c.quality;
            if(c.mode==M::off){ImGui::TextDisabled("Turn on frame generation first");return;}
            options("Resolution",c.quality,{0,540,720,900,1080},"Original");
            if(q!=c.quality){if(!c.quality)c.autoStart();c.failed=false;}
            const char* amounts[]={"Off","Low","Medium","High"};
            ImGui::PushID("blur");ImGui::TextUnformatted("Motion blur in games");
            for(int i=0;i<4;i++){ImGui::SameLine();if(button(amounts[i],c.blur==i))c.blur=i;}
            ImGui::PopID();
            return;
        }
        if(tab==1){
        if(old!=c.mode||base!=c.base||goal!=c.target||generator!=c.generator()){c.resetMeter();measured.fill(false);}
        if(button("Low latency",c.low))c.low^=1;
        ImGui::SameLine();if(button("Force 120 Hz",c.force120))c.force120^=1;
        int guard=c.guard;if(ImGui::SliderInt("Guard",&guard,0,100))c.setGuard(std::clamp(guard,0,100));
        return;
        }
        options("Base FPS",c.base,{30,40,60});
        if(base!=c.base){c.resetMeter();measured.fill(false);}
        options("Speed %",c.speed,{50,100,200,400});
        const char* paths[]={"Orbit","Horizontal","Vertical","Cuts"};
        for(int i=0;i<4;i++){if(i)ImGui::SameLine();if(button(paths[i],c.path==i))c.path=i;}
        if(ImGui::Button("Start benchmark"))c.startTest();
        ImGui::SameLine();if(ImGui::Button("Quit"))quit=true;
        if(c.bench==2){
            ImGui::TextColored(mint,"Average %.1f FPS",c.benchFps);
            ImGui::Text("Deviation %.2f ms   Longest frame %.2f ms",c.jitter,c.worst);
            if(c.gpuSamples)ImGui::Text("Frame generation %.2f ms",c.benchMs);
        }
    }
};

VULKAN_EXAMPLE_MAIN()
