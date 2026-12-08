#!/bin/bash
# Audio configuration for Nokia N8
# TPA6130A2 headphone amp on I2C1 + McBSP2 for I2S audio
#
# Audio path: CPU McBSP2 (I2S) → TPA6130A2 amp → headphone jack
# Digital microphones via McBSP (or PDM on some variants)
#
# ALSA card: "N8Audio" (via ASoC machine driver)

set -euo pipefail

CARD=0
MIXER="amixer -c $CARD"

configure_audio() {
    echo "=== Audio Configuration ==="

    # Check if sound card exists
    if [ ! -e /proc/asound/card${CARD} ]; then
        echo "Sound card $CARD not found"
        echo "Checking available cards..."
        cat /proc/asound/cards 2>/dev/null || echo "No ALSA cards"
        return 1
    fi

    echo "Sound card: $(cat /proc/asound/card${CARD}/id)"

    # TPA6130A2 headphone amplifier controls
    # The TPA6130A2 has left/right volume (0-63, 6 bits) + mute
    $MIXER sset 'TPA6130A2 Headphone' 80% unmute 2>/dev/null || true
    $MIXER sset 'TPA6130A2 Left' 48 2>/dev/null || true
    $MIXER sset 'TPA6130A2 Right' 48 2>/dev/null || true

    # McBSP2 DAC output
    $MIXER sset 'DAC' 80% 2>/dev/null || true
    $MIXER sset 'DAC Voice Analog Downlink' 80% 2>/dev/null || true

    # Microphone input
    $MIXER sset 'Analog Left Main Mic' 80% cap 2>/dev/null || true
    $MIXER sset 'Analog Right Sub Mic' 80% cap 2>/dev/null || true

    # Digital mic (if available)
    $MIXER sset 'Digimic' 80% cap 2>/dev/null || true

    # Echo cancellation (hardware)
    $MIXER sset 'Sidetone' 0% mute 2>/dev/null || true

    echo "Audio configured"
    echo ""
    echo "Controls:"
    $MIXER scontents 2>/dev/null | grep "Simple mixer control" || true
}

# Audio playback test
test_playback() {
    echo "Testing audio playback..."

    # Generate a 440Hz sine wave (1 second, 16-bit, 48kHz, mono)
    if command -v aplay >/dev/null 2>&1; then
        # Use ALSA aplay
        python3 -c "
import struct, math, sys
rate=48000; dur=1; freq=440
samples = [int(32767 * math.sin(2 * math.pi * freq * t / rate)) for t in range(rate * dur)]
# WAV header
data = b''.join(struct.pack('<h', s) for s in samples)
hdr = struct.pack('<4sI4s4sIHHIIHH4sI',
    b'RIFF', 36 + len(data), b'WAVE', b'fmt ', 16, 1, 1, rate, rate*2, 2, 16,
    b'data', len(data))
sys.stdout.buffer.write(hdr + data)
" | aplay -D plughw:${CARD},0 -f S16_LE -r 48000 -c 1 2>/dev/null
        echo "440Hz tone played on card $CARD"
    else
        echo "aplay not found — install alsa-utils"
    fi
}

# Audio recording test
test_recording() {
    echo "Testing audio recording (3 seconds)..."
    if command -v arecord >/dev/null 2>&1; then
        arecord -D plughw:${CARD},0 -f S16_LE -r 48000 -c 1 -d 3 /tmp/webb_mic_test.wav 2>/dev/null
        echo "Recorded to /tmp/webb_mic_test.wav"
        ls -lh /tmp/webb_mic_test.wav
    else
        echo "arecord not found"
    fi
}

# Volume control
set_volume() {
    local level="${1:-80}"
    echo "Setting volume to ${level}%"
    $MIXER sset 'TPA6130A2 Headphone' "${level}%" 2>/dev/null || true
    $MIXER sset 'DAC' "${level}%" 2>/dev/null || true
}

# Mute/unmute
mute() {
    echo "Muting audio"
    $MIXER sset 'TPA6130A2 Headphone' mute 2>/dev/null || true
}

unmute() {
    echo "Unmuting audio"
    $MIXER sset 'TPA6130A2 Headphone' unmute 2>/dev/null || true
}

case "${1:-configure}" in
    configure) configure_audio ;;
    test)      test_playback ;;
    record)    test_recording ;;
    volume)    set_volume "$2" ;;
    mute)      mute ;;
    unmute)    unmute ;;
    *)
        echo "Usage: $0 {configure|test|record|volume <0-100>|mute|unmute}"
        ;;
esac
