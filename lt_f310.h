#ifndef F310_H
#define F310_H

#include <inttypes.h>
#include <math.h>

struct logitech_f310_state
{
	int fd;
	uint16_t buttons;
	uint8_t left_trigger;
	uint8_t right_trigger;
	int16_t left_joystick_horizontal;
	int16_t left_joystick_vertical;
	int16_t right_joystick_horizontal;
	int16_t right_joystick_vertical;
};


#define BUTTON_LB_MASK		0x0001
#define BUTTON_RB_MASK		0x0002
#define BUTTON_HOME_MASK	0x0004
#define BUTTON_BUMP_MASK	0x0003

#define BUTTON_A_MASK 		0x0010
#define BUTTON_B_MASK 		0x0020
#define BUTTON_X_MASK 		0x0040
#define BUTTON_Y_MASK 		0x0080
#define BUTTON_ALPH_MASK	0x00F0

#define DPAD_UP_MASK		0x0100
#define DPAD_DOWN_MASK		0x0200
#define DPAD_LEFT_MASK		0x0400
#define DPAD_RIGHT_MASK		0x0800
#define DPAD_MASK		0x0F00

#define BUTTON_START_MASK	0x1000
#define BUTTON_BACK_MASK	0x2000

#define BUTTON_LS_MASK		0x4000
#define BUTTON_RS_MASK		0x8000
#define BUTTON_STICK_MASK	0xC000



struct logitech_f310_state *F310_INIT();
int F310_RELEASE(struct logitech_f310_state*);
int F310_POLL(struct logitech_f310_state*);


double F310_LEFT_THETA(const struct logitech_f310_state*);
double F310_RIGHT_THETA(const struct logitech_f310_state*);

double F310_LEFT_DIST(const struct logitech_f310_state*);
double F310_RIGHT_DIST(const struct logitech_f310_state*);

#endif

