"""Reviewed source sites documented in docs/cpp-13-explicit-errors.md."""

BOUNDARIES = {
    (
        "src/cli/private/command_line.cpp",
        "dh::cli::namespace_definition::argument_path(std::string_view)",
        "a2f780705013fccb9c77eb387319fc8682087a4298cb153ba227e84b5064c124",
    ),
    (
        "src/cli/private/render_names.hpp",
        "dh::cli::display_path(std::filesystem::path, bool)",
        "be3ec111867ac3513b1b9ac08a996071c4663f43e67f5f41ac8a18a369454580",
    ),
    (
        "src/cli/private/render_names.hpp",
        "dh::cli::native_display_path(std::filesystem::path)",
        "ffe5513f16f4d96d666a91114fda28205a590ccf02f42c860ae12e1361a2af1f",
    ),
    (
        "src/git/private/workspace_inputs.cpp",
        "dh::source_control::git_detail::scratch_name()",
        "673c88b61916baa501be5551d1596cc6b695dad3699e9e1bf142c33bd2dc9e41",
    ),
    (
        "src/platform_contracts/public/paths.hpp",
        "dh::platform::path_from_utf8(std::string_view)",
        "6e39493e899b801e101cbc4c71865b889864d40a216e9cb3529aa308defc167b",
    ),
    (
        "src/platform_contracts/public/paths.hpp",
        "dh::platform::path_to_utf8(std::filesystem::path)",
        "106dccc33072babd7a52da5659e2e3a081517535460bb30653d486057dcd9833",
    ),
    (
        "src/platform_contracts/public/publication_paths.hpp",
        "dh::platform::generic_path_to_utf8(std::filesystem::path)",
        "1a12712037cb4ff935429a36e7480e683a3c1d9107c634b1e00bd14c24409508",
    ),
    (
        "src/unreal/private/build_evidence.cpp",
        "dh::unreal_detail::namespace_definition::manifest_text(fs::path)",
        "19f40695667a50064e51d138f8645a2208904566edc85e4531c41bae5de7403e",
    ),
}

GUARANTEES = {
    (
        "src/models/public/legacy/host_target.hpp",
        "current_host_target (declaration)",
        "c0a25a4bb1280ae850025079addda90773ab2a0706e01f091f5ba6fd4be3a586",
    ),
    (
        "src/platform_contracts/public/effects.hpp",
        "cancellation_requested (declaration)",
        "84e23f5292d1d6b8be4322a104c46542eaca925c0532f348f9d7e8c59363765b",
    ),
    (
        "src/platform_contracts/public/network_logon.hpp",
        "clear_credential (declaration)",
        "cd9f736a05f3b5d29600550301a3d9e66eb5de174dd2e13a6af6fcc5fdd5a041",
    ),
    (
        "src/platform_contracts/public/windows_files.hpp",
        "discard_open_file (declaration)",
        "6ac86b68d20ec610490b69de16b1580c41f83031437ddec33a2ae524f095a066",
    ),
    (
        "src/platform_services/private/effects_posix.cpp",
        "current_host_target (declaration)",
        "c249a38fb113a89517b63d94f606ac45ac73349a1d5af512a058f8f537f8b800",
    ),
    (
        "src/platform_services/private/effects_posix.cpp",
        "cancellation_requested (declaration)",
        "8bb6529047937945ef67adb87aa04f6bffee6b6be398ab2f81cc7a4b90fc4443",
    ),
    (
        "src/platform_services/private/effects_windows.cpp",
        "current_host_target (declaration)",
        "f04560298e6ce0e7d79ffe5cf3f190f24fd57d82e33b2245d70f1dd51ab95e01",
    ),
    (
        "src/platform_services/private/effects_windows.cpp",
        "cancellation_requested (declaration)",
        "5c0f94340522b2d4499feea3e50f3f4d40fc1bf048e83f69653fe70c1dd8283f",
    ),
    (
        "src/platform_services/private/network_logon_posix.cpp",
        "clear_credential (declaration)",
        "0d119c35102eee9bf676b6d193731bc638a049057fac13eb968c97f059ee8647",
    ),
    (
        "src/platform_services/private/network_logon_windows.cpp",
        "clear_credential (declaration)",
        "627356895496f806c6c3373333a77c01dd363389089a8a2a2d03db172f0ca008",
    ),
    (
        "src/platform_services/private/windows_handle.hpp",
        "operator() (declaration)",
        "40b5d8c0b29ad9faa43f56be204fade9bccc5b6aee1a828a3421c6796fd24f48",
    ),
    (
        "src/provisioning/private/setup_staging_windows.hpp",
        "Handle (declaration)",
        "2f700efdb77abb8cb20c739524477d4f7b2d0d414e819ff25ee30fcefb77fb31",
    ),
    (
        "src/result/public/result.hpp",
        "Error (declaration)",
        "9810bd41d5074bedf197971f66ce3d41e07f5f92c2075688e47d039e96dbc00d",
    ),
    (
        "src/result/public/result.hpp",
        "success (declaration)",
        "e069985bd14556caa4dda06478fd367a399b29ef1d8ce8e8176fd5e5a1aa27e2",
    ),
    (
        "src/result/public/result.hpp",
        "success (declaration)",
        "63849cabe36beef7f08e1d22722cb5ea0776012903df8353830bf92692764914",
    ),
    (
        "src/result/public/result.hpp",
        "failure (declaration)",
        "773211e9d39a8cbbd17fabad3ac646cbf7ab061288d5e8c387622bedde2dee61",
    ),
    (
        "src/result/public/result.hpp",
        "has_value (declaration)",
        "709cbaeb3dcfa802753fadc3551722c5829e66c06c6856d48d43f4cea05b5796",
    ),
    (
        "src/result/public/result.hpp",
        "dh::Result::() const noexcept",
        "f528ed9466c83e9bb5203b1ea8f461ce0961ca6233e199746f9ae8bb8938085b",
    ),
    (
        "src/result/public/result.hpp",
        "value_if (declaration)",
        "9d4ef2ac29479db2ee85f1fbb224f58f8df2d07443e81de92228af03d335722b",
    ),
    (
        "src/result/public/result.hpp",
        "value_if (declaration)",
        "896984c1ccfa8328a4b0b9d818e08271ccd72c4550ce6f2d6f986ad188a0f4f2",
    ),
    (
        "src/result/public/result.hpp",
        "error_if (declaration)",
        "ce4ebde0d5dfa8732f2acd190472236f940eff5de10ef5b141b718f477584d3f",
    ),
    (
        "src/result/public/result.hpp",
        "error_if (declaration)",
        "7549835ab39e4e9c4781786a3d0be0c87d60f77d8c83f01fa598cc40f8c88252",
    ),
    (
        "src/result/public/result.hpp",
        "Result (declaration)",
        "b7179de1148890d583eb2a473e211d563c0f1198c86af6507ed55b59d74b30b3",
    ),
}
