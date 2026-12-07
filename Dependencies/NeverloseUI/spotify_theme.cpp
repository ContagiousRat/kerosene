#include "spotify_theme.hpp"

#include <Windows.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
namespace fs = std::filesystem;

namespace {

    std::wstring Widen( const std::string& in )
    {
        if ( in.empty( ) )
            return {};
        const int n = ::MultiByteToWideChar( CP_UTF8, 0, in.c_str( ), ( int )in.size( ), nullptr, 0 );
        std::wstring out( ( size_t )n, L'\0' );
        ::MultiByteToWideChar( CP_UTF8, 0, in.c_str( ), ( int )in.size( ), out.data( ), n );
        return out;
    }

    std::string Narrow( const std::wstring& in )
    {
        if ( in.empty( ) )
            return {};
        const int n = ::WideCharToMultiByte( CP_UTF8, 0, in.c_str( ), ( int )in.size( ), nullptr, 0, nullptr, nullptr );
        std::string out( ( size_t )n, '\0' );
        ::WideCharToMultiByte( CP_UTF8, 0, in.c_str( ), ( int )in.size( ), out.data( ), n, nullptr, nullptr );
        return out;
    }

    std::wstring Sanitise( std::wstring v )
    {
        for ( wchar_t& c : v )
            if ( ::wcschr( L"\\/:*?\"<>|", c ) )
                c = L'_';
        return v;
    }

    std::wstring ExeDir( )
    {
        wchar_t path[ MAX_PATH ]{};
        const DWORD n = ::GetModuleFileNameW( nullptr, path, MAX_PATH );
        if ( !n || n >= MAX_PATH )
            return {};
        std::wstring full( path, path + n );
        const size_t slash = full.find_last_of( L"\\/" );
        if ( slash == std::wstring::npos )
            return {};
        return full.substr( 0, slash + 1 );
    }

    // spotify_gif next to the exe first, then the process cwd (same order gifbg should use).
    std::vector<std::wstring> GifFolders( )
    {
        std::vector<std::wstring> out;
        const std::wstring exe = ExeDir( );
        if ( !exe.empty( ) )
            out.push_back( exe + L"spotify_gif\\" );
        wchar_t cwd[ MAX_PATH ]{};
        if ( ::GetCurrentDirectoryW( MAX_PATH, cwd ) )
            out.push_back( std::wstring( cwd ) + L"\\spotify_gif\\" );
        return out;
    }

    bool IsThemeExt( const std::wstring& ext );

    // Shipped art next to the exe (Build\spotify_themes) and the source assets folder.
    std::vector<std::wstring> BundledThemeFolders( )
    {
        std::vector<std::wstring> out;
        const std::wstring exe = ExeDir( );
        if ( !exe.empty( ) ) {
            out.push_back( exe + L"spotify_themes\\" );
            out.push_back( exe + L"..\\kerosene\\assets\\spotify_themes\\" );
        }
        wchar_t cwd[ MAX_PATH ]{};
        if ( ::GetCurrentDirectoryW( MAX_PATH, cwd ) )
            out.push_back( std::wstring( cwd ) + L"\\spotify_themes\\" );
        return out;
    }

    void SeedBundledThemes( const std::wstring& dest_dir )
    {
        if ( dest_dir.empty( ) )
            return;
        ::CreateDirectoryW( dest_dir.c_str( ), nullptr );
        std::error_code ec;
        for ( const std::wstring& src : BundledThemeFolders( ) ) {
            if ( !fs::exists( src, ec ) )
                continue;
            for ( fs::directory_iterator it( src, ec ), end; it != end && !ec; it.increment( ec ) ) {
                if ( !it->is_regular_file( ec ) || ec )
                    continue;
                if ( !IsThemeExt( it->path( ).extension( ).wstring( ) ) )
                    continue;
                const std::wstring dst = dest_dir + it->path( ).filename( ).wstring( );
                if ( ::GetFileAttributesW( dst.c_str( ) ) != INVALID_FILE_ATTRIBUTES )
                    continue;
                ::CopyFileW( it->path( ).c_str( ), dst.c_str( ), TRUE );
            }
        }
    }

    const wchar_t* ExtForBytes( const std::vector<uint8_t>& bytes )
    {
        if ( bytes.size( ) >= 3 && bytes[ 0 ] == 0xFF && bytes[ 1 ] == 0xD8 && bytes[ 2 ] == 0xFF )
            return L".jpg";
        if ( bytes.size( ) >= 8
            && bytes[ 0 ] == 0x89 && bytes[ 1 ] == 0x50 && bytes[ 2 ] == 0x4E && bytes[ 3 ] == 0x47 )
            return L".png";
        if ( bytes.size( ) >= 6
            && bytes[ 0 ] == 'G' && bytes[ 1 ] == 'I' && bytes[ 2 ] == 'F' )
            return L".gif";
        if ( bytes.size( ) >= 12
            && bytes[ 0 ] == 'R' && bytes[ 1 ] == 'I' && bytes[ 2 ] == 'F' && bytes[ 3 ] == 'F'
            && bytes[ 8 ] == 'W' && bytes[ 9 ] == 'E' && bytes[ 10 ] == 'B' && bytes[ 11 ] == 'P' )
            return L".webp";
        return L".jpg";
    }

    bool IsThemeExt( const std::wstring& ext )
    {
        return _wcsicmp( ext.c_str( ), L".gif" ) == 0
            || _wcsicmp( ext.c_str( ), L".jpg" ) == 0
            || _wcsicmp( ext.c_str( ), L".jpeg" ) == 0
            || _wcsicmp( ext.c_str( ), L".png" ) == 0
            || _wcsicmp( ext.c_str( ), L".webp" ) == 0;
    }

    std::wstring StemName( const std::string& artist, const std::string& title )
    {
        const std::wstring wa = Sanitise( Widen( artist ) );
        const std::wstring wt = Sanitise( Widen( title ) );
        std::wstring stem = !wt.empty( ) ? ( !wa.empty( ) ? wa + L" - " + wt : wt ) : wa;
        if ( stem.empty( ) )
            stem = L"theme";
        return Sanitise( stem );
    }

}

namespace spotify_theme {

    bool IsNone( const char* key ) { return !key || !key[ 0 ]; }
    bool IsLive( const char* key ) { return key && _stricmp( key, "live" ) == 0; }
    bool IsNamed( const char* key ) { return key && key[ 0 ] && !IsLive( key ); }

    std::wstring DirW( )
    {
        char* ad = nullptr;
        size_t n = 0;
        _dupenv_s( &ad, &n, "APPDATA" );
        std::string base = ( ad && ad[ 0 ] ) ? std::string( ad ) : std::string( );
        if ( ad )
            free( ad );
        if ( base.empty( ) )
            return L".\\Module\\spotify_themes\\";
        return Widen( base + "\\Module\\spotify_themes\\" );
    }

    std::string DirA( )
    {
        return Narrow( DirW( ) );
    }

    void EnsureDir( )
    {
        char* ad = nullptr;
        size_t n = 0;
        _dupenv_s( &ad, &n, "APPDATA" );
        if ( ad && ad[ 0 ] ) {
            std::string root = std::string( ad ) + "\\Module";
            CreateDirectoryA( root.c_str( ), nullptr );
            CreateDirectoryA( ( root + "\\config" ).c_str( ), nullptr );
            CreateDirectoryA( ( root + "\\configs" ).c_str( ), nullptr );
            CreateDirectoryA( ( root + "\\themes" ).c_str( ), nullptr );
            CreateDirectoryA( ( root + "\\spotify_themes" ).c_str( ), nullptr );
            CreateDirectoryA( ( root + "\\info" ).c_str( ), nullptr );
            CreateDirectoryA( ( root + "\\auth" ).c_str( ), nullptr );
        }
        if ( ad )
            free( ad );
        CreateDirectoryA( ".\\Module", nullptr );
        CreateDirectoryA( ".\\Module\\spotify_themes", nullptr );
    }

    void CollectThemes( std::vector<std::string>& out, const fs::path& dir )
    {
        std::error_code ec;
        if ( !fs::exists( dir, ec ) )
            return;
        for ( fs::directory_iterator it( dir, ec ), end; it != end && !ec; it.increment( ec ) ) {
            if ( !it->is_regular_file( ec ) || ec )
                continue;
            if ( !IsThemeExt( it->path( ).extension( ).wstring( ) ) )
                continue;
            const std::string stem = Narrow( it->path( ).stem( ).wstring( ) );
            if ( stem.empty( ) )
                continue;
            if ( std::find_if( out.begin( ), out.end( ), [ & ]( const std::string& s ) {
                    return _stricmp( s.c_str( ), stem.c_str( ) ) == 0;
                } ) == out.end( ) )
                out.push_back( stem );
        }
    }

    std::vector<std::string> List( )
    {
        StartRemoteSync( );
        EnsureDir( );
        std::vector<std::string> out;
        CollectThemes( out, DirW( ) );
        for ( const std::wstring& folder : GifFolders( ) )
            CollectThemes( out, folder );
        for ( const std::wstring& folder : BundledThemeFolders( ) )
            CollectThemes( out, folder );
        std::sort( out.begin( ), out.end( ), []( const std::string& a, const std::string& b ) {
            return _stricmp( a.c_str( ), b.c_str( ) ) < 0;
        } );
        return out;
    }

    std::wstring PathForStem( const std::string& stem )
    {
        if ( stem.empty( ) )
            return {};
        static const wchar_t* k_exts[] = { L".gif", L".jpg", L".jpeg", L".png", L".webp" };
        std::vector<std::wstring> roots;
        roots.push_back( DirW( ) );
        for ( const std::wstring& folder : GifFolders( ) )
            roots.push_back( folder );
        for ( const std::wstring& folder : BundledThemeFolders( ) )
            roots.push_back( folder );
        const std::wstring safe = Sanitise( Widen( stem ) );
        for ( const std::wstring& root : roots ) {
            for ( const wchar_t* ext : k_exts ) {
                const std::wstring path = root + safe + ext;
                if ( ::GetFileAttributesW( path.c_str( ) ) != INVALID_FILE_ATTRIBUTES )
                    return path;
            }
        }
        return DirW( ) + safe + L".gif";
    }

    bool SaveCurrent( const std::string& artist, const std::string& title,
        const std::vector<uint8_t>& art_bytes, std::string& out_stem )
    {
        out_stem.clear( );
        EnsureDir( );

        const std::wstring wa = Sanitise( Widen( artist ) );
        const std::wstring wt = Sanitise( Widen( title ) );
        const std::wstring stem = StemName( artist, title );

        // 1) Matching GIF from spotify_gif\ (exe dir / cwd).
        std::wstring src;
        for ( const std::wstring& folder : GifFolders( ) ) {
            const std::wstring candidates[] = {
                ( !wa.empty( ) && !wt.empty( ) ) ? folder + wa + L" - " + wt + L".gif" : L"",
                !wt.empty( ) ? folder + wt + L".gif" : L"",
                !wa.empty( ) ? folder + wa + L".gif" : L"",
                folder + L"default.gif",
            };
            for ( const std::wstring& c : candidates ) {
                if ( c.empty( ) )
                    continue;
                if ( ::GetFileAttributesW( c.c_str( ) ) == INVALID_FILE_ATTRIBUTES )
                    continue;
                src = c;
                break;
            }
            if ( !src.empty( ) )
                break;
        }

        if ( !src.empty( ) ) {
            const std::wstring dst = DirW( ) + stem + L".gif";
            if ( !::CopyFileW( src.c_str( ), dst.c_str( ), FALSE ) )
                return false;
            out_stem = Narrow( stem );
            return !out_stem.empty( );
        }

        // 2) No GIF on disk — persist the album art currently shown in the Spotify widget.
        if ( art_bytes.empty( ) )
            return false;

        const std::wstring dst = DirW( ) + stem + ExtForBytes( art_bytes );
        std::ofstream file( fs::path( dst ), std::ios::binary | std::ios::trunc );
        if ( !file )
            return false;
        file.write( reinterpret_cast<const char*>( art_bytes.data( ) ),
            ( std::streamsize )art_bytes.size( ) );
        if ( !file )
            return false;

        out_stem = Narrow( stem );
        return !out_stem.empty( );
    }

    void StartRemoteSync( )
    {
        static bool seeded = false;
        if ( seeded )
            return;
        seeded = true;
        EnsureDir( );
        SeedBundledThemes( DirW( ) );
    }
}
