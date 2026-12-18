#include "unit.h"

struct imageTestState {
	uiImage *image;
};

static int imageSetup(void **state)
{
	struct imageTestState *s;
	uiInitOptions options = {0};

	assert_null(uiInit(&options));
	s = calloc(1, sizeof (struct imageTestState));
	assert_non_null(s);
	s->image = uiNewImage(16, 16);
	assert_non_null(s->image);
	*state = s;
	return 0;
}

static int imageTeardown(void **state)
{
	struct imageTestState *s = *state;

	uiFreeImage(s->image);
	free(s);
	uiUninit();
	return 0;
}

static void imageNew(void **state)
{
	struct imageTestState *s = *state;

	assert_non_null(s->image);
}

static void imageGetSize(void **state)
{
	struct imageTestState *s = *state;
	uiImage *fractional;
	double width, height;

	uiImageGetSize(s->image, &width, &height);
	assert_true(width == 16);
	assert_true(height == 16);

	fractional = uiNewImage(16.5, 12.25);
	assert_non_null(fractional);
	uiImageGetSize(fractional, &width, &height);
	assert_true(width == 16.5);
	assert_true(height == 12.25);
	uiFreeImage(fractional);
}

static void imageAppendRepresentations(void **state)
{
	struct imageTestState *s = *state;
	unsigned char pixels1x[16 * 16 * 4] = {0};
	unsigned char pixels2x[32 * 32 * 4] = {0};
	double width, height;

	pixels1x[0] = 0x20;
	pixels1x[1] = 0x40;
	pixels1x[2] = 0x60;
	pixels1x[3] = 0x80;
	uiImageAppend(s->image, pixels1x, 16, 16, 16 * 4);
	uiImageAppend(s->image, pixels2x, 32, 32, 32 * 4);
	uiImageGetSize(s->image, &width, &height);
	assert_true(width == 16);
	assert_true(height == 16);
}

static void imageAppendPaddedStride(void **state)
{
	struct imageTestState *s = *state;
	unsigned char pixels[2 * 12] = {0};

	uiImageAppend(s->image, pixels, 2, 2, 12);
}

static void imageCopyOwnsItsImage(void **state)
{
	unsigned char rep1x[4] = {255, 0, 0, 255};
	unsigned char rep2x[16] = {0, 0, 255, 255};
	uiImage *source, *copy;
	double width, height;

	assert_null(uiImageCopy(NULL));
	source = uiNewImage(1.5, 2.25);
	assert_non_null(source);
	uiImageAppend(source, rep1x, 1, 1, 4);
	uiImageAppend(source, rep2x, 2, 2, 8);
	copy = uiImageCopy(source);
	assert_non_null(copy);
	assert_ptr_not_equal(copy, source);
	uiFreeImage(source);

	uiImageGetSize(copy, &width, &height);
	assert_true(width == 1.5);
	assert_true(height == 2.25);
	uiFreeImage(copy);
}

int imageRunUnitTests(void)
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test_setup_teardown(imageNew,
			imageSetup, imageTeardown),
		cmocka_unit_test_setup_teardown(imageGetSize,
			imageSetup, imageTeardown),
		cmocka_unit_test_setup_teardown(imageAppendRepresentations,
			imageSetup, imageTeardown),
		cmocka_unit_test_setup_teardown(imageAppendPaddedStride,
			imageSetup, imageTeardown),
		cmocka_unit_test_setup_teardown(imageCopyOwnsItsImage,
			imageSetup, imageTeardown),
	};

	return cmocka_run_group_tests_name("uiImage", tests, NULL, NULL);
}
