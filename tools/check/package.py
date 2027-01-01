#!/usr/bin/env python3
# Checks the PlatformIO package (library.json at the root) as a project gets it. macOS and Linux, with
# PlatformIO, which fetches its `native` platform the first time:
#
#   tools/check/package.py            in projects for this machine (10 seconds)
#   tools/check/package.py --esp32    and for the ESP32-S3, the examples too (3 minutes)
#
# It checks that:
#   - library.json's version is SR_BACKBUFFER_VERSION, and it compiles the files and has the folders
#     that the ESP-IDF component does (CMakeLists.txt)
#   - the files that it packs are all that a project needs, and so is the whole repository, which a
#     project gets by its URL
#   - a project for a computer builds, without the files for the ESP32, and draws the same pixels as
#     standalone.c does without the package, in each pixel format: so the format and the switches in
#     the project's build_flags reached the library's files
#   - with --esp32, a new Arduino project and a new ESP-IDF one, with the pixel format that isn't the
#     default, build, as do the examples (with Arduino), on the platform that the root's platformio.ini
#     pins, without warnings. They link the drivers of the board that they name and no others
#   - examples/resources uploads the pack of its files (custom_sr_backbuffer_resources) at its
#     partition's offset, a changed file with it, and each mistake in that option fails the build
#
# Everything goes to build/package here.
import argparse, concurrent.futures, glob, json, os, re, shutil, subprocess, sys, tarfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(HERE, 'build', 'package')
LIBRARIES = ('backbuffer', 'sr_3d', 'sr_3d_scene', 'sr_assets')
sys.path.insert(0, os.path.join(REPO, 'tools'))
import pack_resources

# A user's program, which is built and not run: the panel would be the user's. Arduino's calls setup()
# and loop(), ESP-IDF's app_main().
PROGRAM = '''#include "sr_backbuffer.h"
#include "sr_3d.h"
#include "sr_3d_scene.h"
#include "sr_assets.h"
#include "sr_esp32.h"
#include "noto_sans_regular_8pt_7b.h"

#if !defined(SR_PIXEL_RGB565)
#error "the project's pixel format didn't reach it"
#endif

static esp_lcd_panel_io_handle_t io;
static esp_lcd_panel_handle_t panel;
static sr_display_t* display;

static void start(void)
{
    display = sr_esp32_display_create(io, panel, 320, 170);
}

static void draw(void)
{
    if (display == NULL) { return; }
    sr_display_wait(display);
    sr_clear(display->backbuffer, SR_PIXEL_BLACK);
    sr_draw_text(display->backbuffer, SR_CLIP_CHECKED_NONE, 2, "Hi", 4, 50, 0, 0, &noto_sans_regular_8pt_7b, SR_PIXEL_WHITE);
    sr_display_present(display);
}
'''
ARDUINO_MAIN = '''
#include <Arduino.h>

void setup() { start(); }
void loop() { draw(); }
'''
ESP_IDF_MAIN = '''
void app_main(void)
{
    start();
    draw();
}
'''

# The board files that a program links: none, or its board's.
DISPLAY_LILYGO = 'board_lilygo_t_display_s3 buttons_gpio panel_st7789 power_adc sr_esp32_board sr_esp32_board_input'
TOUCH_LILYGO = 'board_lilygo_t_display_s3_amoled_touch buttons_gpio panel_rm67162 power_adc sr_esp32_board sr_esp32_board_i2c sr_esp32_board_input touch_cst816'
TOUCH_WAVESHARE = 'board_waveshare_s3_touch_amoled_1_8 buttons_gpio motion_qmi8658 panel_sh8601 power_axp2101 sr_esp32_board sr_esp32_board_i2c sr_esp32_board_input touch_cst816 touch_ft3x68'


def fail(message):
    sys.exit(f'package.py: {message}')


def find_pio():
    pio = shutil.which('pio') or os.path.expanduser('~/.platformio/penv/bin/pio')
    return pio if os.path.exists(pio) else fail('PlatformIO is not installed')


def read(*path):
    with open(os.path.join(*path), encoding='utf-8') as f:
        return f.read()


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w', encoding='utf-8') as f:
        f.write(text)


def run(*command, env=None, error=None):
    """A command's output. It must fail where error is given, and say that."""
    result = subprocess.run(command, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if (result.returncode != 0) != (error is not None) or (error or '') not in result.stdout:
        print(result.stdout[-6000:])
        fail(f"{' '.join(command)} " + ('failed' if error is None else f'passed, or didn\'t say "{error}"'))
    return result.stdout


def check_manifest():
    """The version, and the component's files and folders."""
    manifest = json.loads(read(REPO, 'library.json'))
    header = read(REPO, 'lib/backbuffer/sr_backbuffer.h')
    version = '.'.join(re.search(rf'^#define SR_BACKBUFFER_VERSION_{part} (\d+)$', header, re.M).group(1)
                       for part in ('MAJOR', 'MINOR', 'PATCH'))
    if manifest['version'] != version:
        fail(f"library.json's version is {manifest['version']} and SR_BACKBUFFER_VERSION is {version}")

    component = read(REPO, 'CMakeLists.txt')
    folders = [folder for entry in manifest['build']['srcFilter'] for folder in re.findall(r'^\+<(.+)/>$', entry)]
    built = {os.path.relpath(path, REPO) for folder in folders for path in glob.glob(f'{REPO}/{folder}/*.c*')}
    for what, ours, theirs in (
            ('sources', built, re.findall(r'"([^"]+\.c(?:pp)?)"', component)),
            ('include folders', {flag[2:] for flag in manifest['build']['flags'] if flag.startswith('-I')},
             re.findall(r'"([^"]+)"', re.search(r'INCLUDE_DIRS(.*?)REQUIRES', component, re.S).group(1)))):
        if set(ours) != set(theirs):
            fail(f"library.json's and CMakeLists.txt's {what} differ: {' '.join(sorted(set(ours) ^ set(theirs)))}")


def native_project(pio, pixel_format, library):
    """Builds and runs standalone.c with the package, and compares its pixels with those without."""
    folder = os.path.join(OUT, f'native_{pixel_format.lower()}')
    flag = f'-DSR_PIXEL_{pixel_format}'
    write(os.path.join(folder, 'platformio.ini'),
          f'[env:native]\nplatform = native\nlib_deps = symlink://{library}\n'
          f'build_flags = -Wall -Werror {flag} -DSR_ASSETS_WRITER=1\n')
    os.makedirs(os.path.join(folder, 'src'))
    shutil.copy(os.path.join(HERE, 'standalone.c'), os.path.join(folder, 'src'))
    run(pio, 'run', '-d', folder)
    drew = run(os.path.join(folder, '.pio/build/native/program')).strip()

    alone = os.path.join(folder, 'alone')
    run('cc', '-w', flag, *(f'-I{REPO}/lib/{name}' for name in LIBRARIES),
        os.path.join(HERE, 'standalone.c'), os.path.join(HERE, 'standalone_libraries.c'), '-o', alone)
    expected = run(alone).strip()
    if not re.fullmatch('[0-9a-f]{8}', drew) or drew != expected:
        fail(f'{pixel_format}: the package drew "{drew}", not "{expected}"')
    print(f'  ok      native {pixel_format}: {drew}')


def esp32_project(pio, folder, drivers):
    """Builds a project's envs, {env: the board files that it links}, through the apps' ccache."""
    name = os.path.basename(folder)
    settings = dict(os.environ, PLATFORMIO_EXTRA_SCRIPTS=f'pre:{REPO}/platforms/esp32/ccache.py')
    for env, expected in drivers.items():
        output = run(pio, 'run', '-d', folder, '-e', env, env=settings)
        if 'warning:' in output:
            print('\n'.join(line for line in output.splitlines() if 'warning:' in line))
            fail(f'{name} builds with warnings')
        # The files of archives that are linked are at the top of the map. The library's alone: ESP-IDF
        # has a touch_sens_hal.c.
        linked = read(folder, '.pio/build', env, 'firmware.map').split('Discarded input sections')[0]
        found = ' '.join(sorted(set(re.findall(
            r'^\S*/libsr_backbuffer\.a\(((?:board|buttons|motion|panel|power|serial|sr_esp32_board|touch)_?[a-z0-9_]*)\.c(?:pp)?\.o\)', linked, re.M))))
        if found != expected:
            fail(f'{name}, {env}: links "{found}", not "{expected}"')
        used = re.findall(r'^(?:RAM|Flash):.*?(\d+) bytes', output, re.M)
        print(f"  ok      {name} {env}: {' bytes of RAM and '.join(used)} of flash")


def check_resources(pio, folder):
    """The resources example's pack, once it has been built: what is in it, and each mistake."""
    env = 'T-Display-S3-AMOLED-touch'
    build = (pio, 'run', '-d', folder, '-e', env)
    files = os.path.join(folder, 'resources')
    partitions = os.path.join(folder, 'partitions.csv')
    table = read(partitions)

    def check_pack():
        # The image of the whole flash, which the platform makes of all that an upload writes.
        pack = pack_resources.pack(files)
        with open(os.path.join(folder, '.pio/build', env, 'firmware.factory.bin'), 'rb') as f:
            f.seek(0x310000)
            if f.read(len(pack)) != pack:
                fail("resources: the pack isn't at its partition's offset in firmware.factory.bin")

    check_pack()
    write(os.path.join(files, 'caption.txt'), 'Another caption\n')
    settings = dict(os.environ, PLATFORMIO_EXTRA_SCRIPTS=f'pre:{REPO}/platforms/esp32/ccache.py')
    run(*build, env=settings)
    check_pack()

    write(os.path.join(files, 'large.bin'), ' ' * 1024 * 1024)
    run(*build, env=settings, error='more than the 1048576 the partition holds')
    os.remove(os.path.join(files, 'large.bin'))
    write(partitions, table.replace('resources, data', 'others,    data'))
    run(*build, env=settings, error='no partition resources in')
    write(partitions, table)
    os.rename(files, files + '_moved')
    run(*build, env=settings, error='"resources resources" isn\'t a partition\'s label and a folder in')
    print('  ok      resources: its pack is uploaded, and mistakes fail the build')


def esp32_projects(pio, package):
    """One after another, as a build edits a file in the framework's package."""
    platform = re.search(r'^platform = (.+)$', read(REPO, 'platformio.ini'), re.M).group(0)
    projects = {'arduino': ('src/main.cpp', ARDUINO_MAIN), 'espidf': ('src/main.c', ESP_IDF_MAIN)}
    for framework, (source, main) in projects.items():
        folder = os.path.join(OUT, framework)
        write(os.path.join(folder, 'platformio.ini'),
              f'[env:{framework}]\n{platform}\nboard = lilygo-t-display-s3\nframework = {framework}\n'
              f'lib_deps = symlink://{package}\nlib_archive = yes\nbuild_flags = -DSR_PIXEL_RGB565\n')
        write(os.path.join(folder, source), PROGRAM + main)
    # The board's, as ESP-IDF's default is 2 MB.
    write(os.path.join(OUT, 'espidf/sdkconfig.defaults'), 'CONFIG_ESPTOOLPY_FLASHSIZE_16MB=y\n')
    examples = {'esp_lcd_panel': {'T-Display-S3': ''},
                'board_touch': {'T-Display-S3-AMOLED-touch': TOUCH_LILYGO, 'Waveshare-S3-Touch-AMOLED': TOUCH_WAVESHARE},
                'resources': {'T-Display-S3-AMOLED-touch': TOUCH_LILYGO, 'T-Display-S3': DISPLAY_LILYGO}}
    missing = {os.path.basename(path) for path in glob.glob(f'{REPO}/examples/*')} ^ set(examples)
    if missing:
        fail(f"examples/ and the examples here differ: {' '.join(sorted(missing))}")
    for name in examples:
        if platform not in read(REPO, 'examples', name, 'platformio.ini').splitlines():
            fail(f"examples/{name}/platformio.ini's platform isn't the root's platformio.ini's")
    for framework in projects:
        esp32_project(pio, os.path.join(OUT, framework), {framework: ''})
    for name, drivers in examples.items():
        esp32_project(pio, os.path.join(package, 'examples', name), drivers)
    check_resources(pio, os.path.join(package, 'examples/resources'))


def main():
    parser = argparse.ArgumentParser(allow_abbrev=False, description='Checks the PlatformIO package.')
    parser.add_argument('--esp32', action='store_true', help='build projects for the ESP32-S3 too')
    args = parser.parse_args()
    pio = find_pio()
    check_manifest()

    shutil.rmtree(OUT, ignore_errors=True)
    package = os.path.join(OUT, 'sr_backbuffer')
    os.makedirs(package)
    archive = os.path.join(OUT, 'sr_backbuffer.tar.gz')
    run(pio, 'pkg', 'pack', '-o', archive, REPO)
    with tarfile.open(archive) as tar:
        tar.extractall(package)
    print(f'  ok      packed: {os.path.getsize(archive) // 1024} KB')

    # The first alone, as it may fetch the platform.
    native_project(pio, 'RGB565_SWAPPED', package)
    with concurrent.futures.ThreadPoolExecutor() as pool:
        projects = [pool.submit(native_project, pio, 'XRGB8888', package),
                    pool.submit(native_project, pio, 'RGB565', REPO)]
        if args.esp32:
            projects.append(pool.submit(esp32_projects, pio, package))
    for project in projects:
        project.result()
    print('package.py: all passed')


if __name__ == '__main__':
    sys.stdout.reconfigure(line_buffering=True)
    main()
