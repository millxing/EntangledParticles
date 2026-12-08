#pragma once
#include <algorithm>
#include <cmath>

// Geometry of the Loupe module. No Rack code is necessary, thus `make test` can check it.
//
// All positions are in pixels of the rack view (the area below the menu bar), with the origin
// at the top left corner of the view.

struct LoupeRect {
	float x = 0.f;
	float y = 0.f;
	float w = 0.f;
	float h = 0.f;

	bool contains(float px, float py) const {
		return px >= x && px < x + w && py >= y && py < y + h;
	}
};

// Zoom settings of the switch on the panel.
static const int LOUPE_FACTOR_COUNT = 4;
static const float LOUPE_FACTORS[LOUPE_FACTOR_COUNT] = {1.5f, 2.f, 3.f, 4.f};
static const int LOUPE_FACTOR_DEFAULT = 1;

// Free space between the zoomed image and the edge of the view.
static const float LOUPE_VIEW_MARGIN = 4.f;
// When the image opens, the mouse pointer is at least this far inside the image.
// Without this distance, a very small mouse movement could close the image again.
static const float LOUPE_MOUSE_PAD = 6.f;
// Distance from the button to the edge of the module.
static const float LOUPE_BUTTON_INSET = 3.f;

// The circle in the top right corner of the module below the mouse pointer.
struct LoupeButton {
	float x = 0.f;
	float y = 0.f;
	float radius = 0.f;
	bool visible = false;

	bool contains(float px, float py) const {
		float dx = px - x;
		float dy = py - y;
		return visible && dx * dx + dy * dy <= radius * radius;
	}
};

static inline float loupeClamp(float value, float low, float high) {
	// If the limits cross, `low` wins.
	return std::max(low, std::min(value, high));
}

// Position of the button.
// `module` is the rectangle of the module on the screen. `zoom` is the zoom of the rack (1 = 100%).
// If the top right corner of the module is not in the view, the button moves to the nearest
// position in the view. If no part of the module can hold the button, the button is not visible.
static inline LoupeButton loupeButton(const LoupeRect& module, const LoupeRect& view, float zoom) {
	LoupeButton button;
	button.radius = loupeClamp(8.f * zoom, 7.f, 11.f);
	// The full button stays this far from the edge of the view. Then the mouse pointer is
	// inside the image when the image opens (see loupeImage).
	const float viewInset = LOUPE_VIEW_MARGIN + LOUPE_MOUSE_PAD;
	const float right = std::min(module.x + module.w - LOUPE_BUTTON_INSET, view.x + view.w - viewInset);
	const float top = std::max(module.y + LOUPE_BUTTON_INSET, view.y + viewInset);
	button.x = right - button.radius;
	button.y = top + button.radius;
	// A module that is narrower than the button gets the button in its centre.
	if (module.w < 2.f * (button.radius + LOUPE_BUTTON_INSET))
		button.x = module.x + module.w / 2.f;
	const bool inModule = module.contains(button.x, button.y);
	const bool inView = button.x - button.radius >= view.x + viewInset
		&& button.x + button.radius <= view.x + view.w - viewInset
		&& button.y - button.radius >= view.y + viewInset
		&& button.y + button.radius <= view.y + view.h - viewInset;
	button.visible = inModule && inView;
	return button;
}

// The zoomed image of a module.
struct LoupeImage {
	LoupeRect rect;      // where the image is on the screen
	float scale = 1.f;   // screen pixels for each module pixel
};

// One axis of the image position.
static inline float loupePlace(float start, float length, float viewStart, float viewLength, float mouse) {
	// Keep the image in the view.
	start = loupeClamp(start, viewStart, viewStart + viewLength - length);
	// Keep the mouse pointer in the image. This rule is the last one, thus it has priority.
	const float pad = std::min(LOUPE_MOUSE_PAD, length / 2.f);
	return loupeClamp(start, mouse - length + pad, mouse - pad);
}

// Size and position of the zoomed image.
// `module` is the rectangle of the module on the screen at the rack zoom `zoom`.
// `factor` is the magnification in relation to the module on the screen (2 = two times the size).
// The image has its centre on the centre of the module. Then it moves, if necessary, to stay in
// the view and to keep the mouse pointer inside. If the image is too large for the view, the
// scale decreases until the full module fits.
static inline LoupeImage loupeImage(const LoupeRect& module, float zoom, float factor,
		const LoupeRect& view, float mouseX, float mouseY) {
	LoupeImage image;
	zoom = std::max(zoom, 1e-3f);
	// Size of the module at 100%.
	const float width = std::max(module.w / zoom, 1.f);
	const float height = std::max(module.h / zoom, 1.f);
	const float freeWidth = std::max(view.w - 2.f * LOUPE_VIEW_MARGIN, 1.f);
	const float freeHeight = std::max(view.h - 2.f * LOUPE_VIEW_MARGIN, 1.f);
	const float fit = std::min(freeWidth / width, freeHeight / height);
	image.scale = std::min(zoom * factor, fit);
	image.rect.w = width * image.scale;
	image.rect.h = height * image.scale;
	image.rect.x = loupePlace(module.x + module.w / 2.f - image.rect.w / 2.f, image.rect.w,
		view.x + LOUPE_VIEW_MARGIN, freeWidth, mouseX);
	image.rect.y = loupePlace(module.y + module.h / 2.f - image.rect.h / 2.f, image.rect.h,
		view.y + LOUPE_VIEW_MARGIN, freeHeight, mouseY);
	return image;
}
