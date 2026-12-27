/*
 * PS5 Vulkan Template - the base class's console parts: the pad and the screenshot.
 *
 * VulkanExampleBase calls these from its PS5 render loop and submitFrame
 * (base/vulkanexamplebase.cpp, VK_EXAMPLE_PS5).
 *
 * Copyright (C) 2026 Mihawk
 *
 * This code is licensed under the MIT license (MIT) (http://opensource.org/licenses/MIT)
 */

#include "vulkanexamplebase.h"
#include "ps5_samples.h"

/* The overlay keeps upstream's look unless the UI module restyles it in the
 * title's theme (ps5/ui/overlay_theme.cpp defines these without weak). */
__attribute__((weak)) void ps5StyleOverlay(ImGuiStyle &)
{
}

__attribute__((weak)) bool ps5OverlayFont(std::string &, float &)
{
	return false;
}

/* One pad state for the whole title, so a button held while one sample ends
 * and the next starts is not seen as a new press by the next. */
struct pad &ps5_pad()
{
	static struct pad pad{};
	return pad;
}

void VulkanExampleBase::ps5HandleInput()
{
	struct pad &pad = ps5_pad();
	pad_poll(&pad);
	// No imgui.ini: window positions are not kept between runs
	ImGui::GetIO().IniFilename = nullptr;
	// OPTIONS ends the sample and goes back to the launcher's menu. In a title
	// with one program there is no menu to go back to: it shows and hides the
	// settings, as the touch pad's button does (F1 on a desktop)
	if ((pad.pressed & PAD_OPTIONS) && !ps5.ownOverlay && ps5.optionsEnds) {
		quit = true;
	}
	if ((pad.pressed & (ps5.optionsEnds ? PAD_TOUCH_PAD : PAD_TOUCH_PAD | PAD_OPTIONS)) && !ps5.ownOverlay) {
		ui.visible = !ui.visible;
	}

	// The overlay's widgets are reached with the D-pad: cross acts, circle cancels,
	// L1 and R1 change windows, L2 and R2 change a slider slower or faster. The
	// current context is the overlay's, or the one a sample made itself (imgui)
	ImGuiIO &io = ImGui::GetIO();
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
	io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
	memset(io.NavInputs, 0, sizeof(io.NavInputs));
	if (ui.visible) {
		const auto held = [&](uint32_t button) { return (pad.held & button) ? 1.0f : 0.0f; };
		io.NavInputs[ImGuiNavInput_Activate] = held(PAD_CROSS);
		io.NavInputs[ImGuiNavInput_Cancel] = held(PAD_CIRCLE);
		io.NavInputs[ImGuiNavInput_Input] = held(PAD_TRIANGLE);
		io.NavInputs[ImGuiNavInput_Menu] = held(PAD_SQUARE);
		io.NavInputs[ImGuiNavInput_DpadLeft] = held(PAD_LEFT);
		io.NavInputs[ImGuiNavInput_DpadRight] = held(PAD_RIGHT);
		io.NavInputs[ImGuiNavInput_DpadUp] = held(PAD_UP);
		io.NavInputs[ImGuiNavInput_DpadDown] = held(PAD_DOWN);
		io.NavInputs[ImGuiNavInput_FocusPrev] = held(PAD_L1);
		io.NavInputs[ImGuiNavInput_FocusNext] = held(PAD_R1);
		io.NavInputs[ImGuiNavInput_TweakSlow] = pad.l2;
		io.NavInputs[ImGuiNavInput_TweakFast] = pad.r2;
	}

	// The sticks move the camera: the left one turns it (or walks, for a
	// first-person camera), the right one zooms (or looks around)
	gamePadState.axisLeft = glm::vec2(pad.left_x, pad.left_y);
	gamePadState.axisRight = glm::vec2(pad.right_x, pad.right_y);
	if (ps5.ownOverlay) {
		return;
	}
	if (camera.type == Camera::CameraType::firstperson) {
		camera.updatePad(gamePadState.axisLeft, gamePadState.axisRight, frameTimer);
		return;
	}
	const float degreesPerSecond = 90.0f;
	if (pad.left_x != 0.0f || pad.left_y != 0.0f) {
		camera.rotate(glm::vec3(-pad.left_y, pad.left_x, 0.0f) * degreesPerSecond * frameTimer);
	}
	if (pad.right_y != 0.0f) {
		// In proportion to the distance, so a close camera and a far one zoom alike
		const float distance = std::max(1.0f, std::abs(camera.position.z));
		camera.translate(glm::vec3(0.0f, 0.0f, -pad.right_y * distance * frameTimer));
	}
}

