#include "control.hpp"
#include <chrono>
#include <ctime>
#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Globalization.h>

namespace automation = xaml::Automation;
namespace foundation = winrt::Windows::Foundation;
namespace globalization = winrt::Windows::Globalization;

struct uiDateTimePicker {
	WinUIControl base;
	controls::CalendarDatePicker calendar{nullptr};
	controls::TimePicker clock{nullptr};
	winrt::event_token dateChanged{};
	winrt::event_token timeChanged{};
	std::tm value{};
	void (*onChanged)(uiDateTimePicker *, void *) = nullptr;
	void *data = nullptr;
	bool settingTime = false;
};

static void readDate(const SYSTEMTIME &date, std::tm &value)
{
	value.tm_year = date.wYear - 1900;
	value.tm_mon = date.wMonth - 1;
	value.tm_mday = date.wDay;
	value.tm_wday = date.wDayOfWeek;
}

static bool writeTime(const std::tm &value, SYSTEMTIME &local)
{
	if (value.tm_year < 1601 - 1900 || value.tm_year > 9999 - 1900 ||
		value.tm_mon < 0 || value.tm_mon > 11 || value.tm_mday < 1 || value.tm_mday > 31 ||
		value.tm_hour < 0 || value.tm_hour > 23 || value.tm_min < 0 || value.tm_min > 59 ||
		value.tm_sec < 0 || value.tm_sec > 59)
		return false;

	local.wYear = static_cast<WORD>(value.tm_year + 1900);
	local.wMonth = static_cast<WORD>(value.tm_mon + 1);
	local.wDay = static_cast<WORD>(value.tm_mday);
	local.wHour = static_cast<WORD>(value.tm_hour);
	local.wMinute = static_cast<WORD>(value.tm_min);
	local.wSecond = static_cast<WORD>(value.tm_sec);
	FILETIME validated;
	return SystemTimeToFileTime(&local, &validated) && FileTimeToSystemTime(&validated, &local);
}

static bool toCalendarDate(SYSTEMTIME local, foundation::DateTime &date)
{
	// WinRT carries an instant. Use local noon to display the requested civil day
	// without interpreting the caller's clock time as an instant.
	local.wHour = 12;
	local.wMinute = 0;
	local.wSecond = 0;
	SYSTEMTIME utc;
	FILETIME filetime;
	if (!TzSpecificLocalTimeToSystemTimeEx(nullptr, &local, &utc) ||
		!SystemTimeToFileTime(&utc, &filetime))
		return false;
	date = winrt::clock::from_file_time(filetime);
	return true;
}

static bool fromCalendarDate(foundation::DateTime date, SYSTEMTIME &local)
{
	const FILETIME filetime = winrt::clock::to_file_time(date);
	SYSTEMTIME utc;
	return FileTimeToSystemTime(&filetime, &utc) &&
		SystemTimeToTzSpecificLocalTimeEx(nullptr, &utc, &local);
}

static void destroyPicker(uiControl *control)
{
	auto *picker = uiDateTimePicker(control);

	if (picker->calendar)
		picker->calendar.DateChanged(picker->dateChanged);
	if (picker->clock)
		picker->clock.TimeChanged(picker->timeChanged);
	uiprivWinUIDestroyChild(picker);
}

void uiDateTimePickerTime(uiDateTimePicker *picker, struct tm *time)
{
	*time = picker->value;
}

void uiDateTimePickerSetTime(uiDateTimePicker *picker, const struct tm *time)
{
	SYSTEMTIME local{};
	foundation::DateTime date{};

	if (!writeTime(*time, local) || (picker->calendar && !toCalendarDate(local, date)))
		return;

	WinUIEventGuard guard(picker->settingTime);
	if (picker->calendar) {
		if (date < picker->calendar.MinDate())
			picker->calendar.MinDate(date);
		if (date > picker->calendar.MaxDate())
			picker->calendar.MaxDate(date);
		picker->calendar.Date(winrt::box_value(date).as<foundation::IReference<foundation::DateTime>>());
	}
	if (picker->clock)
		picker->clock.Time(std::chrono::hours(local.wHour) + std::chrono::minutes(local.wMinute));
	readDate(local, picker->value);
	picker->value.tm_hour = local.wHour;
	picker->value.tm_min = local.wMinute;
	picker->value.tm_sec = local.wSecond;
	picker->value.tm_isdst = -1;
}

void uiDateTimePickerOnChanged(uiDateTimePicker *picker, void (*callback)(uiDateTimePicker *, void *), void *data)
{
	picker->onChanged = callback;
	picker->data = data;
}

static uiDateTimePicker *newPicker(bool date, bool time)
{
	auto *picker = uiprivWinUINewControl<struct uiDateTimePicker>(uiDateTimePickerSignature, "uiDateTimePicker");
	xaml::FrameworkElement element{nullptr};

	if (date) {
		picker->calendar = controls::CalendarDatePicker();
		picker->calendar.DateFormat(L"shortdate");
		element = picker->calendar;
	}
	if (time) {
		picker->clock = controls::TimePicker();
		picker->clock.ClockIdentifier(globalization::Calendar().GetClock());
		element = picker->clock;
	}
	if (date && time) {
		controls::StackPanel stack;
		controls::ContentControl container;

		stack.Spacing(4);
		automation::AutomationProperties::SetName(picker->calendar, L"Date");
		automation::AutomationProperties::SetName(picker->clock, L"Time");
		stack.Children().Append(picker->calendar);
		stack.Children().Append(picker->clock);
		container.HorizontalContentAlignment(xaml::HorizontalAlignment::Stretch);
		container.IsTabStop(false);
		container.Content(stack);
		element = container;
	}
	uiprivWinUIInitChild(picker->base, element, destroyPicker);

	SYSTEMTIME now;
	GetLocalTime(&now);
	std::tm initial{};
	readDate(now, initial);
	initial.tm_hour = now.wHour;
	initial.tm_min = now.wMinute;
	initial.tm_sec = now.wSecond;
	uiDateTimePickerSetTime(picker, &initial);

	if (date) {
		picker->dateChanged = picker->calendar.DateChanged([picker](auto const &, auto const &args) {
			if (picker->settingTime)
				return;
			const auto selected = args.NewDate();
			SYSTEMTIME local;
			if (!selected || !fromCalendarDate(selected.Value(), local))
				return;
			auto &value = picker->value;
			if (value.tm_year == local.wYear - 1900 && value.tm_mon == local.wMonth - 1 && value.tm_mday == local.wDay)
				return;
			readDate(local, value);
			uiprivWinUIInvokeCallback(picker, picker->onChanged, picker->data);
		});
	}
	if (time) {
		picker->timeChanged = picker->clock.TimeChanged([picker](auto const &, auto const &args) {
			if (picker->settingTime)
				return;
			const auto minutes = std::chrono::duration_cast<std::chrono::minutes>(args.NewTime()).count();
			const auto hour = static_cast<int>(minutes / 60);
			const auto minute = static_cast<int>(minutes % 60);
			auto &value = picker->value;
			if (minutes < 0 || minutes >= 24 * 60 || (value.tm_hour == hour && value.tm_min == minute))
				return;
			value.tm_hour = hour;
			value.tm_min = minute;
			// The native time picker edits hours and minutes. Preserve seconds set by the C API.
			uiprivWinUIInvokeCallback(picker, picker->onChanged, picker->data);
		});
	}
	return picker;
}

uiDateTimePicker *uiNewDateTimePicker(void)
{
	return newPicker(true, true);
}

uiDateTimePicker *uiNewDatePicker(void)
{
	return newPicker(true, false);
}

uiDateTimePicker *uiNewTimePicker(void)
{
	return newPicker(false, true);
}
