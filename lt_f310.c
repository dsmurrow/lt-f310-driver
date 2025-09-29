#include "lt_f310.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define DEVICE "/dev/f310_"

int device_number = 0;
char filename_buffer[20];

// TODO: Make device_number a freelist and either dynamically allocate filename_buffer to accomodate for very large numbers or implement a cap (which would involve keeping a list of every instantiated state struct in order to close them all)


struct logitech_f310_state *F310_INIT()
{
	struct logitech_f310_state *state =
		calloc(1, sizeof(struct logitech_f310_state));

	if(state == NULL) return NULL;

	sprintf(&filename_buffer[0], "%s%d", DEVICE, device_number++);

	state->fd = open(filename_buffer, O_RDONLY);
	if(state->fd == -1)
	{
		free(state);
		return NULL;
	}


	return state;
}

int F310_RELEASE(struct logitech_f310_state *state)
{
	if(state == NULL) return -1;

	close(state->fd);

	free(state);

	return 0;
}

static int state_fill(struct logitech_f310_state *dest, const uint8_t *src)
{
	#define ASSIGN_16(field) \
		field = 0;\
		field |= ((uint16_t)src[i++]) << 8;\
		field |= src[i++];
		

	if(dest == NULL || src == NULL)
		return -1;

	int i = 2;
	ASSIGN_16(dest->buttons);

	dest->left_trigger = src[i++];
	dest->right_trigger = src[i++];

	memcpy(&dest->left_joystick_horizontal, &src[i], 8);

	#undef ASSIGN_16
	return 0;
}

int F310_POLL(struct logitech_f310_state *state)
{
	uint8_t buffer[32];
	int retval;
	struct logitech_f310_state old = *state;

	if(state == NULL) return -1;

	retval = read(state->fd, &buffer[0], 32);

	state_fill(state, &buffer[0]);

	if(!memcmp(state, &old, sizeof(struct logitech_f310_state))) return 1;

	return 0;
}

static double theta(double x, double y)
{
	const double PI = 3.1415926;

	if(x == 0.0 && y == 0.0) return 0.0;
	if(x == 0.0)
	{
		return PI + ((PI / 2.0) * (y > 0.0 ? -1.0 : 1.0));
	}

	double theta = atan(y / x);

	if(x < 0.0) theta += PI;
	else if(y < 0.0) theta += 2 * PI;

	return theta;
}

#define _JS_OFFSET	-128

static double convert_js(int16_t n)
{
	return n + _JS_OFFSET;
}

#ifndef F310_RADIAN
#define PI 3.1415926
#endif

double F310_LEFT_THETA(const struct logitech_f310_state *state)
{
	double x = convert_js(state->left_joystick_horizontal);
	double y = convert_js(state->left_joystick_vertical);

#ifdef F310_RADIAN
	return theta(x, y);
#else
	return (theta(x, y) / PI) * 180.0;
#endif
}

double F310_RIGHT_THETA(const struct logitech_f310_state *state)
{
	double x = convert_js(state->right_joystick_horizontal);
	double y = convert_js(state->right_joystick_vertical);

#ifdef F310_RADIAN
	return theta(x, y);
#else
	return (theta(x, y) / PI) * 180.0;
#endif
}

#ifndef F310_RADIAN
#undef PI
#endif

#define _JS_MAX 	32639.0
#define _JS_MIN		32896.0

static double normalize(double x)
{
	return x < 0.0 ? x / _JS_MIN : x / _JS_MAX; 
}

double F310_LEFT_DIST(const struct logitech_f310_state *state)
{
	double x = normalize(convert_js(state->left_joystick_horizontal));
	double y = normalize(convert_js(state->left_joystick_vertical));

	return hypot(x, y);
}

double F310_RIGHT_DIST(const struct logitech_f310_state *state)
{
	double x = convert_js(state->right_joystick_horizontal);
	double y = convert_js(state->right_joystick_vertical);

	return hypot(normalize(x), normalize(y));
}

#undef _JS_OFFSET
#undef _JS_MAX
#undef _JS_MIN

