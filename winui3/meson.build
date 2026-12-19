# Keep the experimental C API subset in its own build configuration.
if not libui_MSVC or host_machine.cpu_family() != 'x86_64'
	error('The WinUI 3 prototype requires MSVC x64.')
endif

packages = get_option('winui3_nuget_packages')
if packages == ''
	error('Set -Dwinui3_nuget_packages to the restored Windows App SDK NuGet package directory.')
endif

winui = packages / 'microsoft.windowsappsdk.winui/2.3.0'
foundation = packages / 'microsoft.windowsappsdk.foundation/2.3.5'
interactive = packages / 'microsoft.windowsappsdk.interactiveexperiences/2.1.3'
runtime = packages / 'microsoft.windowsappsdk.runtime/2.3.1'
webview = packages / 'microsoft.web.webview2/1.0.3719.77/lib/Microsoft.Web.WebView2.Core.winmd'
cppwinrt = find_program(packages / 'microsoft.windows.cppwinrt/3.0.260715.1/bin/cppwinrt.exe')

python = import('python').find_installation()
sdk_metadata = run_command(python, '-c',
	'import os; from pathlib import Path; print(Path(os.environ["WindowsSdkDir"]) / "UnionMetadata" / os.environ["WindowsSDKVersion"].rstrip(chr(92)) / "Windows.winmd")',
	check: true).stdout().strip()
projection = meson.current_build_dir() / 'projection'
projection_stamp = custom_target('winui3-projection',
	output: 'winui3-projection.h',
	command: [python, files('project.py'), cppwinrt, projection, '@OUTPUT@',
		sdk_metadata, winui / 'metadata', foundation / 'metadata',
		interactive / 'metadata/10.0.18362.0', webview])

bootstrap = foundation / 'runtimes/win-x64/native/Microsoft.WindowsAppRuntime.Bootstrap.dll'
custom_target('winui3-bootstrap',
	input: bootstrap,
	output: 'Microsoft.WindowsAppRuntime.Bootstrap.dll',
	command: [python, '-c', 'import shutil, sys; shutil.copyfile(*sys.argv[1:])', '@INPUT@', '@OUTPUT@'],
	build_by_default: true)

cpp = meson.get_compiler('cpp')
user32 = cpp.find_library('user32')
winui_libs = [
	cpp.find_library('windowsapp'),
	user32,
	cpp.find_library('ole32'),
	cpp.find_library('uuid'),
	cpp.find_library('comctl32'),
	cpp.find_library('comdlg32'),
	cpp.find_library('d2d1'),
	cpp.find_library('dwrite'),
	cpp.find_library('windowscodecs'),
	cpp.find_library('delayimp'),
	cpp.find_library('Microsoft.WindowsAppRuntime.Bootstrap', dirs: foundation / 'lib/native/x64'),
	cpp.find_library('Microsoft.UI.Dispatching', dirs: interactive / 'lib/native/x64'),
]
dialog_manifest = import('windows').compile_resources('../windows/resources.rc',
	depend_files: ['../windows/libui.manifest'])
libui_winui3 = shared_library('ui',
	['backend.cpp', 'widgets.cpp', 'containers.cpp', 'numbers.cpp', 'choices.cpp', '../common/control.c',
		'../common/debug.c', '../common/shouldquit.c', 'menu.cpp', '../windows/stddialogs.cpp',
		'datetimepicker.cpp', 'colorbutton.cpp', 'fontbutton.cpp', '../windows/fontmatch.cpp',
		'table.cpp', '../common/table.c', '../common/tablemodel.c', '../common/tablevalue.c',
		'area.cpp', 'bitmap.cpp', 'imageview.cpp', 'toolbar.cpp', '../windows/image.cpp',
		'../windows/draw.cpp', '../windows/drawmatrix.cpp', '../windows/drawpath.cpp',
		'../windows/drawtext.cpp', '../windows/dwrite.cpp', '../windows/attrstr.cpp', '../windows/graphemes.cpp',
		'../windows/opentype.cpp', '../windows/utf16.cpp', '../common/attribute.c', '../common/attrlist.c',
		'../common/attrstr.c', '../common/matrix.c', '../common/opentype.c', '../common/utf.c',
		projection_stamp, dialog_manifest],
	name_prefix: 'lib',
	c_args: ['-Dlibui_EXPORTS', '-DLIBUI_USE_WINUI3'],
	cpp_args: ['-Dlibui_EXPORTS', '-DLIBUI_USE_WINUI3', '-I' + projection],
	dependencies: winui_libs,
	include_directories: [include_directories('..'), include_directories('.'),
		include_directories(foundation / 'include', interactive / 'include',
			runtime / 'include', winui / 'include', is_system: true)],
	override_options: ['cpp_std=c++17'],
	link_args: ['/DELAYLOAD:Microsoft.UI.Windowing.Core.dll'])

if get_option('examples')
	gallery_images = import('windows').compile_resources('gallery.rc',
		depend_files: ['gallery_resources.h', 'crys.png', 'toolbar-icons.rgba', 'toolbar-icons.LICENSE'])
	executable('winui3-stepping', 'stepping.c',
		include_directories: include_directories('..'),
		link_with: libui_winui3)
	executable('winui3-controlgallery', ['control_gallery.c', gallery_images],
		include_directories: include_directories('..'),
		dependencies: user32,
		link_with: libui_winui3)
endif
if get_option('tests')
	winui3_control_test = executable('winui3-control-test', 'test_controls.c',
		include_directories: include_directories('..'),
		link_with: libui_winui3)
	test('winui3 controls', winui3_control_test, suite: 'winui3')
endif
message('WinUI 3 backend builds the stepping example and mini gallery for the implemented API subset.')
