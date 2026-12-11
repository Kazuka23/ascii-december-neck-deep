# ASCII Door — Windows 11 Terminal Edition

This project runs the ASCII door animation **directly inside the terminal**. It does not render or export an MP4 video.

## Files

Keep these files in the same project folder:

```text
ASCII-Door/
├── ascii_door_windows.cpp
├── assets.h                 # keep the original assets.h from the project
├── build_windows.bat
└── door_lirik.mp4            # soundtrack source
```

## Requirements

- Windows 10/11
- MSYS2 UCRT64 GCC or Visual Studio C++ Build Tools
- FFmpeg available in `PATH` (only needed for soundtrack playback)
- A terminal that supports ANSI escape sequences, such as the VS Code integrated terminal or Windows Terminal

The Windows build uses the WinMM `PlaySound` API for playback. FFmpeg extracts the audio track from the supplied MP4 into a temporary WAV file. The temporary WAV is deleted when the program exits. No WSL, FFprobe, FFplay, or video encoder is needed.

## Build

1. Install MSYS2 from https://www.msys2.org/ if GCC is not already available.
2. Open **MSYS2 UCRT64** and install GCC:

   ```bash
   pacman -Syu
   pacman -S mingw-w64-ucrt-x86_64-gcc
   ```

3. Make sure `C:\msys64\ucrt64\bin` is in `PATH`, or let `build_windows.bat` add it when MSYS2 is installed in its default location.
4. Double-click `build_windows.bat`, or run it from the VS Code PowerShell terminal:

   ```powershell
   .\build_windows.bat
   ```

The output executable is `ascii_door.exe`.

## Run in the terminal

Open the VS Code terminal in the project folder and run:

```powershell
.\ascii_door.exe
```

When `door_lirik.mp4` is present in the current folder, the program automatically:

1. Extracts its audio track to a temporary WAV file using FFmpeg.
2. Starts audio playback through Windows.
3. Animates the ASCII door directly in the terminal.
4. Displays the lyric lines using the existing per-word timestamps.
5. Stops after the soundtrack timeline ends and restores the terminal.

You can specify another soundtrack:

```powershell
.\ascii_door.exe --audio "another_song.mp4"
```

Run the animation without soundtrack:

```powershell
.\ascii_door.exe --silent
```

Press **Ctrl+C** to stop early and restore the terminal.

## Important timing note

The `LYRICS` table, `TITLE_END_MS`, `AUDIO_END_MS`, and `LYRIC_OFFSET_MS` values are retained from the previously calibrated source. This Windows terminal port does not recalculate or rewrite any lyric timestamps. The display is updated at the configured frame rate (30 FPS by default), so actual visual refresh is quantized to the terminal frame interval.

## Notes

- This is a terminal application. It does **not** create `door_output.mp4`.
- `assets.h` is required and must remain the original asset file from the project.
- FFmpeg is needed only to decode the MP4 soundtrack into a temporary WAV file.
- No `ffprobe` or `ffplay` is required.
