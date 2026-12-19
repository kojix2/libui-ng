#include <stdio.h>
#include "../ui.h"

static void onClicked(uiButton *button, void *data)
{
	puts("Click callback received");
	uiQuit();
}

static int onClosing(uiWindow *window, void *data)
{
	uiWindow **remainingWindow = (uiWindow **) data;

	*remainingWindow = NULL;
	uiQuit();
	return 1;
}

int main(void)
{
	uiInitOptions options = {0};
	const char *error;
	uiWindow *window;
	uiButton *button;

	options.Size = sizeof options;
	error = uiInit(&options);
	if (error != NULL) {
		fprintf(stderr, "%s\n", error);
		uiFreeInitError(error);
		return 1;
	}

	window = uiNewWindow("libui-ng WinUI 3", 420, 240, 0);
	button = uiNewButton("Quit from C callback");
	uiButtonOnClicked(button, onClicked, NULL);
	uiWindowOnClosing(window, onClosing, &window);
	uiWindowSetChild(window, uiControl(button));

	uiMainSteps();
	if (uiMainStep(0) == 0) {
		uiControlDestroy(uiControl(window));
		uiUninit();
		return 1;
	}
	puts("Nonblocking step returned");
	fflush(stdout);

	uiControlShow(uiControl(window));
	while (uiMainStep(1))
		;
	puts("Stepped event loop exited");
	if (window != NULL)
		uiControlDestroy(uiControl(window));
	uiUninit();
	return 0;
}
