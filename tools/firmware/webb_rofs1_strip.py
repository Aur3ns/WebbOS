#!/usr/bin/env python3
"""
Generate strip list and injection manifest for Webb ROFS1.
Strips S60 bloatware, keeps networking/security/comms stack, injects Webb tools.
"""

import os

ROFS1_BIN = "Build-Artifacts/n8-firmware/rofs1/sys/bin"

# Categories to STRIP completely
STRIP_PATTERNS = [
    # Browser
    'browser', 'webkit', 'javascript',
    # Qt (not needed for terminal-based WebbOS)
    'qt',
    # Java ME
    'java', 'jclcdc', 'j9vm', 'jrt', 'midp',
    # Flash
    'flash', 'swf',
    # Camera (UI apps, not drivers)
    'cameraapp', 'camcorder', 'cxeengine', 'cxeqt', 'cxeviewfinder',
    # Media player apps (not codecs used by system)
    'musicplayer', 'videoplayer', 'videotelui', 'mediaplayer',
    # Nokia Store / Ovi
    'ovistore', 'ovisync', 'ovimaps',
    # Email (using our encrypted messaging)
    'freestylemail', 'emailclient',
    # S60 UI apps we don't need
    'calendar', 'phonebook', 'messaging', 'gallery',
    'calculator', 'clock', 'notes', 'recorder',
    'homescreen', 'profiles', 'themes',
    # Games
    'game',
]

# Files to ALWAYS KEEP even if matching strip patterns
KEEP_ALWAYS = {
    # Crypto / security
    'libcrypto.dll', 'libssl.dll', 'eaptlspeap.dll',
    'xmlseccrypto.dll', 'certmanui.dll', 'x509certnameparser.dll',
    'certmanpkcs12.dll', 'certmanuipkcs12.dll',
    # WiFi
    'cmpluginwlan.dll', 'wlansniffer.exe', 'wpapadapter.dll',
    'd2dwlanconnector.dll', 'wlanengine.dll', 'wlanutil.dll',
    'wlanssid.dll', 'wlanqtutils.dll', 'wlanplugin.dll',
    # Bluetooth
    'btengsrv.exe', 'obexutils.dll', 'obexservicesendutils.dll',
    # Network
    'httpfsys.dll', 'esock.dll',
    # Console
    'econs.dll',
}

def main():
    files = os.listdir(ROFS1_BIN)
    strip_list = []
    keep_list = []

    for f in sorted(files):
        fl = f.lower()

        if fl in KEEP_ALWAYS:
            keep_list.append(f)
            continue

        should_strip = False
        for pattern in STRIP_PATTERNS:
            if pattern in fl:
                should_strip = True
                break

        if should_strip:
            strip_list.append(f)
        else:
            keep_list.append(f)

    strip_size = sum(os.path.getsize(os.path.join(ROFS1_BIN, f)) for f in strip_list)
    keep_size = sum(os.path.getsize(os.path.join(ROFS1_BIN, f)) for f in keep_list)

    print(f"ROFS1 sys/bin: {len(files)} files total")
    print(f"  STRIP: {len(strip_list)} files ({strip_size/1024/1024:.1f} MB)")
    print(f"  KEEP:  {len(keep_list)} files ({keep_size/1024/1024:.1f} MB)")

    # Write strip list
    strip_path = "Build-Work/n8-rom/webb_rofs1_strip.txt"
    os.makedirs(os.path.dirname(strip_path), exist_ok=True)
    with open(strip_path, "w") as f:
        f.write("# Webb ROFS1 strip list — S60 bloatware\n")
        f.write(f"# {len(strip_list)} files, {strip_size/1024/1024:.1f} MB\n")
        for name in sorted(strip_list):
            f.write(f"{name}\n")

    print(f"\nStrip list written to {strip_path}")

    # Show what we're stripping
    print(f"\nTop stripped files:")
    stripped_with_size = [(f, os.path.getsize(os.path.join(ROFS1_BIN, f))) for f in strip_list]
    for name, sz in sorted(stripped_with_size, key=lambda x: -x[1])[:15]:
        print(f"  {name:45s} {sz/1024:>8.0f} KB")

if __name__ == "__main__":
    os.chdir(os.path.join(os.path.dirname(__file__), "../.."))
    main()
