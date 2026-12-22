#pragma once
#include <QIcon>

namespace desktop::icons {
enum class Ink { Muted, Accent, White, Success, Amber };
QIcon line(const char* path, Ink ink = Ink::Muted);

// Vector paths on a 24-unit grid, shared by the tab strip and action buttons.
inline constexpr auto File = "M6 3h8l5 5v13H5V3zm8 0v6h5m-9-6v2m0 3v2m0 3v2";
inline constexpr auto More = "M5 12h.1m6.9 0h.1m6.9 0h.1";
inline constexpr auto Ok = "M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0Zm-14 0 3 3 5-6";
inline constexpr auto Warning = "M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0Zm-10-5v6m0 4v-.3";
inline constexpr auto Extract = "M3 4h18v4H3zM5 8v11a1 1 0 0 0 1 1h2m8 0h2a1 1 0 0 0 1-1V8m-7 13v-9m-3.5 3.5L12 12l3.5 3.5";
inline constexpr auto Compress = "M3 4h18v4H3zM5 8v11a1 1 0 0 0 1 1h12a1 1 0 0 0 1-1V8m-9 4h4";
inline constexpr auto Tasks = "M3 6l1.5 1.5L8 4m3.5 2H21M3 12l1.5 1.5L8 10m3.5 2H21M3 18l1.5 1.5L8 16m3.5 2H21";
inline constexpr auto Sun = "M12 2v2m0 16v2M2 12h2m16 0h2M5 5l1.5 1.5m11 11L19 19M5 19l1.5-1.5m11-11L19 5M16.25 12a4.25 4.25 0 1 1-8.5 0 4.25 4.25 0 1 1 8.5 0";
inline constexpr auto Moon = "M20.6 14A9 9 0 0 1 10 3.4 9 9 0 1 0 20.6 14Z";
inline constexpr auto Close = "M5.5 5.5l13 13M18.5 5.5l-13 13";
inline constexpr auto Plus = "M5 12h14M12 5v14";
inline constexpr auto Folder = "M3 6a2 2 0 0 1 2-2h5l3 3h6a2 2 0 0 1 2 2v9a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2Z";
inline constexpr auto FolderAdd = "M20 11V9a2 2 0 0 0-2-2h-6L9 4H4a2 2 0 0 0-2 2v12a2 2 0 0 0 2 2h8m6-7v8m-4-4h8";
inline constexpr auto Trash = "M4 6h16m-14 0 1 14h10l1-14m-9 0V3h6v3m-5 4v6m4-6v6";
inline constexpr auto Down = "m6 9 6 6 6-6";
inline constexpr auto Direct = "M4 14v5a1 1 0 0 0 1 1h14a1 1 0 0 0 1-1v-5m-8 1V3M7 10l5 5 5-5";
inline constexpr auto Key = "M10.2 13.8a5.8 5.8 0 1 0-1.4-2L2 18.6V22h4v-3h3v-2.5ZM15.7 8.3h.1";
inline constexpr auto Eye = "M2 12q10-15 20 0-10 15-20 0Zm13 0a3 3 0 1 1-6 0 3 3 0 1 1 6 0";
inline constexpr auto Hide = "M3 3l18 18M6 6Q4 8 2 12q6 9 15 5M10 5q7-2 12 7l-2.5 3m-9.6-5.1a3 3 0 0 0 4.2 4.2";
inline constexpr auto Redo = "M20 6v5h-5M20 11a8 8 0 1 0-.9 5";
inline constexpr auto Pause = "M8 5v14M16 5v14";
inline constexpr auto Play = "M6 4v16l14-8Z";
inline constexpr auto Shield = "m12 2 8 3v6q0 7-8 11-8-4-8-11V5ZM8.5 12l2.5 2.5L16 9.5";
inline constexpr auto Settings = "M9.5 4.2 10.2 2h3.6l.7 2.2 1.8.8 2.2-1 2.5 2.5-1 2.2.8 1.8 1.2.4v3l-1.9.7-.8 1.8 1 2.1-2.4 2.4-2.2-1-1.7.7-.6 1.4h-3l-.8-2-1.8-.8-2.1 1-2.5-2.4 1-2.2-.7-1.8-1.5-.5v-3l2-.8.8-1.8-1-2.1L6 3.4l2.2 1ZM15.3 12a3.3 3.3 0 1 1-6.6 0 3.3 3.3 0 1 1 6.6 0";
} // namespace desktop::icons
