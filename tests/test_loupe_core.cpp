// Tests of the Loupe geometry: where the button is, and where the zoomed image is. No Rack code is necessary.
// Run with: make test

#include "LoupeCore.hpp"

#include <cstdio>
#include <cstdlib>

static int failures = 0;
#define CHECK(condition) \
	do { \
		if (!(condition)) { \
			std::printf("FAIL line %d: %s\n", __LINE__, #condition); \
			failures++; \
		} \
	} while (0)

static bool closeTo(float a, float b, float epsilon = 1e-3f) {
	return std::fabs(a - b) <= epsilon;
}

static LoupeRect rect(float x, float y, float w, float h) {
	LoupeRect r;
	r.x = x;
	r.y = y;
	r.w = w;
	r.h = h;
	return r;
}

// True if `inner` is fully in `outer`.
static bool inside(const LoupeRect& inner, const LoupeRect& outer, float epsilon = 1e-2f) {
	return inner.x >= outer.x - epsilon && inner.y >= outer.y - epsilon
		&& inner.x + inner.w <= outer.x + outer.w + epsilon
		&& inner.y + inner.h <= outer.y + outer.h + epsilon;
}

static const LoupeRect VIEW = rect(0, 0, 1600, 1000);

// A module of 8 HP in the middle of a large view, rack zoom 100%.
static void testButtonInCorner() {
	LoupeRect module = rect(500, 200, 120, 380);
	LoupeButton b = loupeButton(module, VIEW, 1.f);
	CHECK(b.visible);
	CHECK(closeTo(b.radius, 8.f));
	// In the top right corner, fully in the module.
	CHECK(closeTo(b.x + b.radius, 620.f - LOUPE_BUTTON_INSET));
	CHECK(closeTo(b.y - b.radius, 200.f + LOUPE_BUTTON_INSET));
	CHECK(b.contains(b.x, b.y));
	CHECK(b.contains(b.x + b.radius - 0.1f, b.y));
	CHECK(!b.contains(b.x + b.radius + 0.5f, b.y));
	CHECK(!b.contains(module.x + 5.f, module.y + 300.f));
}

static void testButtonSize() {
	LoupeRect module = rect(500, 200, 120, 380);
	// The button follows the rack zoom, between two limits.
	CHECK(closeTo(loupeButton(module, VIEW, 0.25f).radius, 7.f));
	CHECK(closeTo(loupeButton(module, VIEW, 1.25f).radius, 10.f));
	CHECK(closeTo(loupeButton(module, VIEW, 4.f).radius, 11.f));
}

// The top right corner of the module is not in the view: the button moves into the view.
static void testButtonStaysInView() {
	// The module goes out of the view on the right and at the top.
	LoupeRect module = rect(1400, -100, 600, 380);
	LoupeButton b = loupeButton(module, VIEW, 1.f);
	CHECK(b.visible);
	CHECK(b.x + b.radius <= VIEW.w - LOUPE_VIEW_MARGIN - LOUPE_MOUSE_PAD + 1e-3f);
	CHECK(b.y - b.radius >= LOUPE_VIEW_MARGIN + LOUPE_MOUSE_PAD - 1e-3f);
	CHECK(module.contains(b.x, b.y));

	// Only a thin strip of the module is in the view: no space for the button.
	LoupeRect strip = rect(1595, 200, 300, 380);
	CHECK(!loupeButton(strip, VIEW, 1.f).visible);
	// The module is fully out of the view.
	LoupeRect away = rect(2000, 200, 120, 380);
	CHECK(!loupeButton(away, VIEW, 1.f).visible);
	LoupeRect above = rect(500, -500, 120, 380);
	CHECK(!loupeButton(above, VIEW, 1.f).visible);
}

// A module that is narrower than the button: the button is in the centre of the module.
static void testButtonOnNarrowModule() {
	LoupeRect module = rect(500, 200, 15, 190);  // 2 HP at 50%
	LoupeButton b = loupeButton(module, VIEW, 0.5f);
	CHECK(b.visible);
	CHECK(closeTo(b.x, 507.5f));
}

// Usual case: the image is two times the module, with the same centre.
static void testImageCentered() {
	LoupeRect module = rect(700, 300, 120, 380);
	LoupeButton b = loupeButton(module, VIEW, 1.f);
	LoupeImage image = loupeImage(module, 1.f, 2.f, VIEW, b.x, b.y);
	CHECK(closeTo(image.scale, 2.f));
	CHECK(closeTo(image.rect.w, 240.f));
	CHECK(closeTo(image.rect.h, 760.f));
	CHECK(closeTo(image.rect.x + image.rect.w / 2.f, 760.f));
	CHECK(closeTo(image.rect.y + image.rect.h / 2.f, 490.f));
	CHECK(inside(module, image.rect));
	CHECK(inside(image.rect, VIEW));
}

// The scale follows the rack zoom: at 50%, a 2x image is the module at 100%.
static void testImageFollowsRackZoom() {
	LoupeRect module = rect(700, 300, 60, 190);  // 8 HP at 50%
	LoupeImage image = loupeImage(module, 0.5f, 2.f, VIEW, 750, 310);
	CHECK(closeTo(image.scale, 1.f));
	CHECK(closeTo(image.rect.w, 120.f));
	CHECK(closeTo(image.rect.h, 380.f));
}

// A module near the edge: the image moves into the view.
static void testImageStaysInView() {
	LoupeRect module = rect(1500, 10, 90, 380);
	LoupeButton b = loupeButton(module, VIEW, 1.f);
	LoupeImage image = loupeImage(module, 1.f, 2.f, VIEW, b.x, b.y);
	CHECK(closeTo(image.scale, 2.f));
	CHECK(inside(image.rect, VIEW));
	CHECK(closeTo(image.rect.x + image.rect.w, VIEW.w - LOUPE_VIEW_MARGIN));
	CHECK(closeTo(image.rect.y, LOUPE_VIEW_MARGIN));
	CHECK(image.rect.contains(b.x, b.y));
}

// The image would be larger than the view: the scale decreases until the module fits.
static void testImageFitsView() {
	// Rack zoom 200%: a 2x image would be 1520 high in a view of 1000.
	LoupeRect module = rect(600, 100, 240, 760);
	LoupeButton b = loupeButton(module, VIEW, 2.f);
	LoupeImage image = loupeImage(module, 2.f, 2.f, VIEW, b.x, b.y);
	CHECK(closeTo(image.rect.h, VIEW.h - 2.f * LOUPE_VIEW_MARGIN));
	CHECK(closeTo(image.scale, (VIEW.h - 2.f * LOUPE_VIEW_MARGIN) / 380.f));
	CHECK(closeTo(image.rect.w / image.rect.h, 120.f / 380.f));
	CHECK(inside(image.rect, VIEW));
	CHECK(image.rect.contains(b.x, b.y));

	// A very wide module: the width is the limit.
	LoupeRect wide = rect(100, 300, 1200, 380);
	LoupeImage wideImage = loupeImage(wide, 1.f, 2.f, VIEW, 1290, 310);
	CHECK(closeTo(wideImage.rect.w, VIEW.w - 2.f * LOUPE_VIEW_MARGIN));
	CHECK(inside(wideImage.rect, VIEW));
}

// Rack zoom so high that the fitted image is smaller than the module on the screen.
// The image must move to the mouse pointer, or it would close immediately.
static void testImageSmallerThanModule() {
	LoupeRect module = rect(-2000, -900, 3840, 3040);  // 60 HP wide... at 800%
	LoupeButton b = loupeButton(module, VIEW, 8.f);
	CHECK(b.visible);
	LoupeImage image = loupeImage(module, 8.f, 2.f, VIEW, b.x, b.y);
	CHECK(image.scale < 8.f);
	CHECK(image.rect.contains(b.x, b.y));
	CHECK(inside(image.rect, VIEW));
}

// Many random modules, zooms, and views. Two rules must always be true when the image opens from the button:
// the image is in the view, and each point of the button is inside the image.
static void testRandomCases() {
	std::srand(12345);
	int visibleCount = 0;
	for (int i = 0; i < 20000; ++i) {
		auto random = [](float low, float high) {
			return low + (high - low) * (std::rand() / (float) RAND_MAX);
		};
		LoupeRect view = rect(0, 0, random(300, 3000), random(250, 1800));
		float zoom = std::pow(2.f, random(-2.f, 3.f));
		float hp = (float) (1 + std::rand() % 60);
		LoupeRect module = rect(random(-1500, view.w + 200), random(-1500, view.h + 200), hp * 15.f * zoom, 380.f * zoom);
		float factor = LOUPE_FACTORS[std::rand() % LOUPE_FACTOR_COUNT];
		LoupeButton b = loupeButton(module, view, zoom);
		if (!b.visible)
			continue;
		visibleCount++;
		CHECK(module.contains(b.x, b.y));
		// The mouse pointer can be at each point of the button. Test the centre and four points on the edge.
		const float points[5][2] = {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}};
		for (int k = 0; k < 5; ++k) {
			float mx = b.x + points[k][0] * b.radius;
			float my = b.y + points[k][1] * b.radius;
			LoupeImage image = loupeImage(module, zoom, factor, view, mx, my);
			bool ok = image.rect.contains(mx, my) && inside(image.rect, view) && image.scale <= zoom * factor + 1e-4f
				&& image.scale > 0.f;
			if (!ok) {
				std::printf("case %d point %d: module %g %g %g %g zoom %g factor %g view %g %g -> image %g %g %g %g mouse %g %g\n",
					i, k, module.x, module.y, module.w, module.h, zoom, factor, view.w, view.h,
					image.rect.x, image.rect.y, image.rect.w, image.rect.h, mx, my);
				CHECK(ok);
				return;
			}
		}
	}
	CHECK(visibleCount > 2000);
}

int main() {
	testButtonInCorner();
	testButtonSize();
	testButtonStaysInView();
	testButtonOnNarrowModule();
	testImageCentered();
	testImageFollowsRackZoom();
	testImageStaysInView();
	testImageFitsView();
	testImageSmallerThanModule();
	testRandomCases();
	if (failures > 0) {
		std::printf("%d check(s) failed\n", failures);
		return 1;
	}
	std::printf("Loupe geometry tests passed\n");
	return 0;
}
