Steam store kit: how to rebuild it after the interface changes.

  O=<work folder>
  ./build_test.sh && ./build/uitest $O/shots fonts 1920 1080 1.2     # 1920 x 1080 screenshots
  python3 tools/steam/art.py "$PWD" $O        # capsules, library art, screenshots -> $O/kit
  python3 tools/steam/trailer.py "$PWD" $O    # $O/Rezidentura-trailer.mp4 (needs ffmpeg)

store_page.txt holds the store text (Steam markup) and the checklist for submission.
