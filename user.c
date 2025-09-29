#include "lt_f310.h"

#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define DEFAULT_DEVICE	"/dev/f310_0"

void get_state(int fd, unsigned char *state)
{
	int retval = 0;

	retval = read(fd, state, 32);
	if(retval < 0)
		fprintf(stderr, "coud not get state to fd=%x\n", fd);
}

void copy_buf(unsigned char *dest, const unsigned char *src, int n)
{
	int i;
	for(i = 0; i < n; i++)
		dest[i] = src[i];
}

int cmp_buf(const unsigned char *a, const unsigned char *b, int n)
{
	int i;
	int cmp = 1;
	for(i = 0; i < n && cmp; i++)
		cmp &= a[i] == b[i];

	return cmp;
}

void print_buf(const unsigned char *buf, int n)
{
	int i;
	for(i = 0; i < n; i++)
		printf("%02x", buf[i]);

	printf("\n");
}

void print_state(const struct logitech_f310_state *state)
{
	int i;
	uint16_t accum = 0;
	const int n_equals = 30;
	for(i = 0; i < n_equals; i++) printf("=");
	printf("\n");


	#define BUTTONS(mask, str) if(state->buttons & mask)\
		{\
			if(accum) printf(" + ");\
			printf("%s", str);\
			accum |= mask;\
		}

	// Start, back, home
	printf("MIDDLE: ");
	BUTTONS(BUTTON_HOME_MASK, "HOME");
	BUTTONS(BUTTON_START_MASK, "START");
	BUTTONS(BUTTON_BACK_MASK, "BACK");
	printf("\n");

	accum = 0;

	// D-Pad
	printf("D-PAD: ");
	BUTTONS(DPAD_UP_MASK, "UP");
	BUTTONS(DPAD_DOWN_MASK, "DOWN");
	BUTTONS(DPAD_LEFT_MASK, "LEFT");
	BUTTONS(DPAD_RIGHT_MASK, "RIGHT");
	printf("\n");

	accum = 0;
	// Letter buttons
	printf("LETTERS: ");
	BUTTONS(BUTTON_A_MASK, "A");
	BUTTONS(BUTTON_B_MASK, "B");
	BUTTONS(BUTTON_X_MASK, "X");
	BUTTONS(BUTTON_Y_MASK, "Y");
	printf("\n");

	accum = 0;

	// Bumpers
	printf("BUMP: ");
	BUTTONS(BUTTON_LB_MASK, "LB");
	BUTTONS(BUTTON_RB_MASK, "RB");
	printf("\n");

	accum = 0;


	printf("LEFT TRIGGER: %" PRIu8 "\n", state->left_trigger);
	printf("RIGHT TRIGGER: %" PRIu8 "\n", state->right_trigger);


	printf("STICK PRESSES: ");
	BUTTONS(BUTTON_LS_MASK, "LS");
	BUTTONS(BUTTON_RS_MASK, "RS");
	printf("\n");

	accum = 0;

	/*printf("LEFT JOYSTICK: %" PRId16 ", %" PRId16 "\n", state->left_joystick_horizontal - 128, state->left_joystick_vertical - 128);
	printf("RIGHT JOYSTICK: %" PRId16 ", %" PRId16 "\n", state->right_joystick_horizontal - 128, state->right_joystick_vertical - 128);*/

	printf("LEFT JOYSTICK: %lf, %lf\n", F310_LEFT_THETA(state), F310_LEFT_DIST(state));
	printf("RIGHT JOYSTICK: %lf, %lf\n", F310_RIGHT_THETA(state), F310_RIGHT_DIST(state));

	#undef BUTTONS
	for(i = 0; i < n_equals; i++) printf("=");
	printf("\n");
}

int sig_caught = 0;

void signal_handler(int sig)
{
	if(sig == SIGINT)
		sig_caught = 1;
}

int main()
{
/*	int fd;
	unsigned char state[32], last_state[32];
	char *dev = DEFAULT_DEVICE;*/

	if(signal(SIGINT, signal_handler) == SIG_ERR)
	{
		fprintf(stderr, "signal function registration failed\n");
		return 1;
	}

	/*fd = open(dev, O_RDONLY);
	if(fd == -1)
	{
		perror("open");
		return 1;
	}

	while(!sig_caught)
	{
		get_state(fd, &state[0]);
		if(!cmp_buf(&state[0], &last_state[0], 32))
		{
			print_buf(&state[0], 20);
			copy_buf(&last_state[0], &state[0], 32);
		}
	}

	printf("\nsignal worked\n");

	close(fd);*/

	int poll;
	struct logitech_f310_state *state = F310_INIT();

	while(!sig_caught)
	{
		poll = F310_POLL(state);
		if(!poll) print_state(state);
	}

	printf("\nending...\n");

	F310_RELEASE(state);

	return 0;
}

