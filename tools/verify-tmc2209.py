#!/usr/bin/env python3
"""Offline artifact/source checks; no device access or network operations."""
import gzip
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess

ROOT = Path(__file__).resolve().parents[1]

def data(path):
    return (ROOT / path).read_bytes()

def digest(path):
    return hashlib.sha256(data(path)).hexdigest()

def artifact(path):
    return {"path": path, "bytes": len(data(path)), "sha256": digest(path)}

def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT, text=True).strip()

def image_check(image):
    assert image[0] == 0xE9 and image[2] == 2 and image[3] >> 4 == 2
    assert struct.unpack_from('<H', image, 12)[0] == 0  # ESP32, DIO, 4 MB
    pos, checksum = 24, 0xEF
    for _ in range(image[1]):
        _, length = struct.unpack_from('<II', image, pos)
        pos += 8
        for byte in image[pos:pos + length]:
            checksum ^= byte
        pos += length
    pos |= 15
    assert image[pos] == checksum and image[23] == 1
    assert image[pos + 1:pos + 33] == hashlib.sha256(image[:pos + 1]).digest()
    return {"chip_id": 0, "mode": "DIO", "flash_MB": 4,
            "segment_checksum": "PASS", "appended_sha256": "PASS"}

def build(env, logname):
    log = data('build_output/logs/' + logname).decode()
    assert '[SUCCESS]' in log and 'error:' not in log
    return {"environment": env, "status": "SUCCESS", "log": 'build_output/logs/' + logname,
            "compiled_objects": log.count('Compiling '),
            "flash_bytes": int(re.search(r'Flash:.*?used (\d+) bytes', log)[1]),
            "static_ram_bytes": int(re.search(r'RAM:.*?used (\d+) bytes', log)[1]),
            "warnings": [line for line in log.splitlines() if 'warning:' in line],
            "artifacts": [artifact('build_output/firmware/' + env + suffix)
                          for suffix in ['.bin', '.factory.bin']]}

baseline = json.loads(data('docs/tmotor-pulse-units-results.json'))
protected = baseline['protected_files_unchanged_sha256'].copy()
for path in ['include/tmotor_display.h', 'include/tmotor_hardware.h',
             'tasmota/user_config_override.h', 'tasmota/include/tasmota_version.h']:
    protected[path] = baseline['other_preserved_sources_sha256'][path]
for path, expected in protected.items():
    assert digest(path) == expected, path
assert git('branch', '--show-current') == 'feature/tmc2209-fish-feeder'

# New GPIO roles must be appended; existing serialized enum IDs are unchanged.
path = 'tasmota/include/tasmota_template.h'
previous = git('show', 'aadd3cd:' + path)
current = data(path).decode()
def gpio_enum(text):
    text = text[text.index('enum UserSelectablePins'):text.index('GPIO_SENSOR_END };')]
    return re.findall(r'GPIO_\w+', text)
assert gpio_enum(previous) == gpio_enum(current)[:-5]

host_log = 'build_output/logs/tmc2209-host-final.log'
assert data(host_log).count(b'PASS:') == 8
release = build('tasmota32-tmotor-hwtest', 'tmc2209-release-build.log')
assert b'Retrieved ' not in data('build_output/logs/tmc2209-release-build.log')
release['clean_empty_object_cache'] = True
release['artifacts'].append(artifact('.pio/build/tasmota32-tmotor-hwtest/firmware.elf'))
app = data(release['artifacts'][0]['path'])
factory = data(release['artifacts'][1]['path'])
assert factory[0xE0000:] == app and len(app) < 0x2D0000
release.update(app_partition_bytes=0x2D0000, app_partition_free_bytes=0x2D0000 - len(app))
embedded = {}
for path, old in baseline['embedded'].items():
    payload = data(path)
    offset = old['offset']
    assert factory[offset:offset + len(payload)] == payload, path
    if path.endswith('partitions.bin'):
        assert digest(path) == old['sha256']
    embedded[path] = dict(artifact(path), offset=offset)
boot_app0 = str(Path.home() / '.local/share/tasmota-platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin')
assert factory[0xE000:0xE000 + len(data(boot_app0))] == data(boot_app0)
embedded[boot_app0] = dict(artifact(boot_app0), offset=0xE000)
headers = {'app': image_check(app),
           'bootloader': image_check(data('.pio/build/tasmota32-tmotor-hwtest/bootloader.bin'))}

# Linked feature-off build, not merely an unreferenced preprocessor assertion.
off_map = gzip.decompress(data('build_output/map/tmotor-base.map.gz')).decode()
for name in ['_ZN6tmotor15HardwareBackend', 'HandleTmc2209', 'Xdrv125']:
    assert name not in off_map
objdump = Path.home() / '.local/share/tasmota-platformio/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp-elf-objdump'
symbols = subprocess.check_output([str(objdump), '-t', '-C',
    str(ROOT / '.pio/build/tasmota32-tmotor-hwtest/firmware.elf')], text=True)
assert any('.iram0.text' in line and 'HardwareBackend::txDone(' in line for line in symbols.splitlines())
release['rmt_callback_iram'] = 'PASS'

sources = set(baseline['tested_sources_sha256'])
sources.update(str(path.relative_to(ROOT)) for glob in
               ['include/tmc2209*.h', 'tests/stepper/*.*', 'tests/stepper/fakes/*.*']
               for path in ROOT.glob(glob))
sources.update(['include/tmotor_policy.h', 'tasmota/include/tasmota_template.h',
                'platformio_tasmota_cenv.ini', 'tools/verify-tmc2209.py'])
result = {
    'date': '2026-12-26', 'source_commit': git('rev-parse', 'HEAD'),
    'scope': 'Optional universal single-motor TMC2209, native GPIO/web, persistent Rsense/reverse/current ceiling, async job events',
    'host_tests': {'status': 'PASS', 'runs': 8, 'ubsan': True, 'c11_header_check': 'PASS',
                   'sdk_http_filesystem': 'simulated; real backend/handler/JSON parser code executed',
                   'event_reentrancy_shutdown': 'PASS, simulated Rules callbacks', 'log': host_log},
    'build': release,
    'compatibility_build': build('tasmota32c3-tmc2209', 'tmc2209-c3-final-build.log'),
    'feature_off_build': build('tmotor-base', 'tmc2209-feature-off-build.log'),
    'feature_off_link_map': 'PASS: no backend, web handler, Xdrv125 symbols',
    'existing_gpio_enum_ids': 'unchanged; five roles appended',
    'protected_files_unchanged_sha256': protected, 'embedded': embedded,
    'partitions': baseline['partitions'], 'image_headers': headers,
    'tested_sources_sha256': {path: digest(path) for path in sorted(sources)},
    'hardware_verification': {'user_reported_prior': ['UART address 3', 'register access',
        'SpreadCycle configuration', 'SSD1306 64x32 uDisplay model 17'],
        'new_features_tested_on_device': False, 'agent_device_access': False,
        'flashed': False, 'pushed': False},
    'logs_sha256': {path: digest(path) for path in [host_log, 'build_output/logs/tmc2209-clean.log',
        'build_output/logs/tmc2209-release-build.log', 'build_output/logs/tmc2209-c3-final-build.log',
        'build_output/logs/tmc2209-feature-off-build.log']},
    'remaining_validation': ['Boot/reset EN and STEP waveforms', 'physical Rsense and actual currents',
        'RAM/latency under real workloads', 'motor load/ramp/reverse/abort',
        'browser JavaScript and rendering', 'real Berry/MQTT event delivery',
        'persistent settings after real reset and power-loss during writes', 'ESP32-C3 electrical operation'],
}
(ROOT / 'docs/tmc2209-results.json').write_text(json.dumps(result, indent=2) + '\n')
print(json.dumps({key: release[key] for key in ['flash_bytes', 'static_ram_bytes',
      'app_partition_free_bytes', 'compiled_objects', 'artifacts']}, indent=2))
print('PASS: offline images, partition/safeboot/OLED preservation, GPIO enum stability, IRAM, feature-off map and build/test evidence')
