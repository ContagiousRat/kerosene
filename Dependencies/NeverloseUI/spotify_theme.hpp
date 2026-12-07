#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Saved Spotify backgrounds for the main menu theme dropdown.
// Files live in %APPDATA%\Module\spotify_themes\ as .gif / .jpg / .png copies.
namespace spotify_theme {

    void EnsureDir( );
    std::wstring DirW( );
    std::string DirA( );

    // Stem names of theme images in the themes folder (sorted).
    std::vector<std::string> List( );

    // Absolute path for a stem (.gif / .jpg / .jpeg / .png), whichever exists.
    std::wstring PathForStem( const std::string& stem );

    // Prefer a matching file from spotify_gif\; otherwise write album-art bytes from Spotify.
    // Returns false if neither a GIF nor art_bytes is available. Writes the saved stem into out_stem.
    bool SaveCurrent( const std::string& artist, const std::string& title,
        const std::vector<uint8_t>& art_bytes, std::string& out_stem );

    // Copy shipped themes from next-to-exe / assets into %APPDATA%\Module\spotify_themes.
    void StartRemoteSync( );

    // Theme key stored in Globals: "" = None, "live" = follow track, else a stem from List().
    bool IsNone( const char* key );
    bool IsLive( const char* key );
    bool IsNamed( const char* key );
}
