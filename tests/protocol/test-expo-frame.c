/*
 * Copyright 2026 Kerem Soke
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Expo with a server-side decorated window: dragging its mirror to another
 * workspace brings the frame along with the content, in the mirror right
 * after the drop as well as on the workspace itself.
 */

#include <stdlib.h>
#include <time.h>

#include <linux/input.h>

#include "harness.h"

#define WORKSPACES 4
#define GAP 16.0
#define WIDTH 300
#define HEIGHT 200

static double scale, left, top, cell_w, cell_h;

static void
grid(void)
{
	double w = HARNESS_OUTPUT_WIDTH, h = HARNESS_OUTPUT_HEIGHT;
	double sx = (w - (WORKSPACES + 1) * GAP) / (WORKSPACES * w);
	double sy = (h - 2 * GAP) / h;

	scale = sx < sy ? sx : sy;
	cell_w = w * scale;
	cell_h = h * scale;
	left = (w - (WORKSPACES * cell_w + (WORKSPACES - 1) * GAP)) / 2;
	top = (h - cell_h) / 2;
}

static double
cell_x(int column)
{
	return left + column * (cell_w + GAP);
}

static void
pause_ms(struct harness *h, int ms)
{
	struct timespec step = { 0, 10 * 1000000L };

	for (int i = 0; i < ms / 10; i++) {
		harness_roundtrip(h);
		nanosleep(&step, NULL);
	}
}

static void
move(struct harness *h, int x, int y)
{
	polo_test_v1_move_pointer(h->test, x, y);
	harness_roundtrip(h);
}

static void
press(struct harness *h, bool pressed)
{
	polo_test_v1_button(h->test, BTN_LEFT,
			    pressed ? WL_POINTER_BUTTON_STATE_PRESSED
				    : WL_POINTER_BUTTON_STATE_RELEASED);
	harness_roundtrip(h);
}

static void
open_expo(struct harness *h)
{
	harness_key(h, KEY_LEFTMETA, true);
	harness_key(h, KEY_E, true);
	harness_key(h, KEY_E, false);
	harness_key(h, KEY_LEFTMETA, false);
	harness_roundtrip(h);
	pause_ms(h, 600);
}

static int
dark_pixels(const uint32_t *pixels, int width, double x1, double y1,
	    double x2, double y2)
{
	int count = 0;

	for (int y = (int)y1; y < (int)y2; y++) {
		for (int x = (int)x1; x < (int)x2; x++) {
			uint32_t p = pixels[y * width + x];

			count += (p >> 16 & 0xff) < 0x10 &&
				 (p >> 8 & 0xff) < 0x10 && (p & 0xff) < 0x10;
		}
	}
	return count;
}

/* The frame above the client area, as mirrored in a cell. */
static int
title_pixels(struct harness *h, int column, int x, int y)
{
	int width, height;
	uint32_t *pixels = harness_capture(h, &width, &height);

	CHECK(pixels, "cannot capture");
	double x1 = cell_x(column) + x * scale, x2 = x1 + WIDTH * scale;
	double y2 = top + y * scale, y1 = y2 - 20 * scale;
	int count = dark_pixels(pixels, width, x1, y1, x2, y2);

	free(pixels);
	return count;
}

int
main(int argc, char **argv)
{
	struct harness *h = harness_start(argc, argv);

	grid();
	harness_set_setting(h, "org.mate.Marco.general", "num-workspaces", "4");
	harness_set_setting(h, "org.mate.polo.effects", "expo-workspace-names",
			    "false");
	harness_set_setting(h, "org.mate.polo.effects", "expo-background",
			    "'solid'");
	harness_move_pointer(h, 300, 300);
	struct harness_window *window =
		harness_window_create_decorated(h, WIDTH, HEIGHT, "frame");
	const struct harness_window_info *info = harness_window_info(window);
	int wx = info->x, wy = info->y;

	CHECK(info->workspace == 0, "the window is on workspace %d",
	      info->workspace);
	move(h, 2, 2);
	open_expo(h);
	CHECK(title_pixels(h, 0, wx, wy) > 0,
	      "no frame above the window's mirror");

	double px = cell_x(0) + (wx + WIDTH / 2) * scale;
	double py = top + (wy + HEIGHT / 2) * scale;
	double tx = px + cell_w + GAP + 200 * scale;
	double ty = py + 150 * scale;

	move(h, (int)px, (int)py);
	press(h, true);
	for (int step = 1; step <= 10; step++)
		move(h, (int)(px + step * (tx - px) / 10),
		     (int)(py + step * (ty - py) / 10));
	press(h, false);
	pause_ms(h, 300);
	info = harness_window_info(window);
	CHECK(info->workspace == 1, "the window went to workspace %d",
	      info->workspace);
	CHECK(info->x - wx > WIDTH / 2, "the window landed at %d,%d from %d,%d",
	      info->x, info->y, wx, wy);

	int old = title_pixels(h, 1, wx, wy);
	int dropped = title_pixels(h, 1, info->x, info->y);

	CHECK(old == 0, "the frame stayed where the window was: %d pixels",
	      old);
	CHECK(dropped > 0, "no frame above the dropped window's mirror");

	harness_window_destroy(window);
	CHECK(harness_stop(h) == 0, "polo did not stop cleanly");
	return 0;
}
