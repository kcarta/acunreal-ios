"""Apply project branding and the ACE release version to a staged Mac app, then renew its ad-hoc signature."""
from datetime import datetime
from pathlib import Path
import plistlib
import re
import shutil
import subprocess
import sys

app = Path(sys.argv[1]).resolve()
root = Path(__file__).resolve().parent
header = root.parents[1] / 'Plugins/ACEClient/Source/ACEClient/Public/ACEClientBuild.h'
text = header.read_text()
release_match = re.search(r'\bReleaseNumber\s*=\s*(\d+)', text)
dusty_match = re.search(r'\bDustyReleaseNumber\s*=\s*(\d+)', text)
version_match = re.search(r'Version\s*=\s*TEXT\("([0-9.]+)"\)', text)
if not release_match or not version_match:
    raise SystemExit(f'Could not read the ACE release version from {header}.')
release = int(release_match.group(1))
version = version_match.group(1)
parts = version.split('.')
if not all(p.isdigit() for p in parts) or not (1 <= len(parts) <= 4):
    raise SystemExit(f'Unexpected ACE version: {version}')
# Apple allows at most three period-separated integers in these keys.
# Fold YYYY.MM.DD.N into YYYY.MMDD.N so the date and release number are kept.
if dusty_match:
    short_version = f'{release}.{int(dusty_match.group(1))}'
elif len(parts) == 4:
    short_version = f'{int(parts[0])}.{int(parts[1]):02d}{int(parts[2]):02d}.{int(parts[3])}'
else:
    short_version = '.'.join(str(int(p)) for p in parts)
# Mac build identity is independent of the shared upstream release number.
# A date/time counter remains monotonic even when correcting a local-only
# release number that had incorrectly advanced beyond the integrated upstream.
now = datetime.now().astimezone()
bundle_version = f'{now.year}.{int(now.strftime("%m%d"))}.{int(now.strftime("%H%M%S"))}'

icon = root / 'Application.icns'
resources = app / 'Contents/Resources'
shutil.copy2(icon, resources / 'Application.icns')
shutil.copy2(icon, resources / 'AppIcon.icns')
info = app / 'Contents/Info.plist'
with info.open('rb') as f:
    data = plistlib.load(f)
data['CFBundleIconFile'] = 'Application.icns'
data.pop('CFBundleIconName', None)
# Draw at the display's native pixels (the Mac interface turns high DPI on; without this
# key macOS would render at point resolution and stretch it, which blurs text).
data['NSHighResolutionCapable'] = True
data['CFBundleShortVersionString'] = short_version
data['CFBundleVersion'] = bundle_version
data['ACEUpstreamVersion'] = version
data['ACEUpstreamReleaseNumber'] = release
if dusty_match:
    data['ACEDustyReleaseNumber'] = int(dusty_match.group(1))
with info.open('wb') as f:
    plistlib.dump(data, f)
subprocess.run([
    'codesign', '--force', '--deep', '--sign', '-',
    '--entitlements', str(root / 'Resources/ACUnreal.Unsandboxed.entitlements'),
    str(app),
], check=True)
subprocess.run(['codesign', '--verify', '--deep', '--strict', str(app)], check=True)
print('AC branding and signature verified:', app)
print('CFBundleShortVersionString:', short_version)
print('CFBundleVersion:', bundle_version)
