#pragma once
// helper-start.txt beside d3d8.dll: whether the last game here used the look helper, and NVIDIA's part of it (DLSS, Ray
// Reconstruction, frame generation). A character's look arrives only at login, so without the note the helper's start
// (under a second, several the first time after an update) and NVIDIA's own (2 s) begin at the first frames in the world.
// With it the next game starts them with itself (look_helper.inl). One line, "helper 1 nvidia 1"; absent or not
// understood: neither.
#include <cstdio>
#include <string>

namespace xi12::native {
struct HelperStartNote {
    bool helper = false, nvidia = false;
    bool operator==(const HelperStartNote &o) const { return helper == o.helper && nvidia == o.nvidia; }
};

inline HelperStartNote read_helper_start_note(const std::wstring &file) {
    HelperStartNote note;
    if (FILE *f = _wfopen(file.c_str(), L"r")) {
        int helper = 0, nvidia = 0;
        if (fscanf_s(f, "helper %d nvidia %d", &helper, &nvidia) == 2)
            note = {helper == 1, helper == 1 && nvidia == 1};
        fclose(f);
    }
    return note;
}

inline bool write_helper_start_note(const std::wstring &file, HelperStartNote note) {
    FILE *f = _wfopen(file.c_str(), L"w");
    if (!f)
        return false;
    const bool written = fprintf(f, "helper %d nvidia %d\n", int(note.helper), int(note.helper && note.nvidia)) > 0;
    return fclose(f) == 0 && written;
}
}
