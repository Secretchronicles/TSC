/***************************************************************************
 * video.cpp  -  General video functions
 *
 * Copyright © 2005 - 2011 Florian Richter
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************/
/*
   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include "../core/string_format.hpp"
#include "../gui/chinese_font.hpp"
#include "../input/replay.hpp"
#include "../core/math/random.hpp"
#include "../core/global_basic.hpp"
#include "loading_screen.hpp"
#include "../user/preferences.hpp"
#include "../core/framerate.hpp"
#include "../core/game_core.hpp"
#include "img_settings.hpp"
#include "img_manager.hpp"
#include "../input/mouse.hpp"
#include "../input/joystick.hpp"
#include "../video/renderer.hpp"
#include "../core/main.hpp"
#include "../core/math/utilities.hpp"
#include "../core/i18n.hpp"
#include "../core/math/size.hpp"
#include "../core/filesystem/filesystem.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../gui/hud.hpp"
#include "video.hpp"

#include <CEGUI/Logger.h>
#include <boost/filesystem/fstream.hpp>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <set>


using namespace std;

namespace TSC {

namespace {
class GameGuiLogger final : public CEGUI::Logger {
public:
    explicit GameGuiLogger(const fs::path& path)
    {
        // CEGUI starts before the image cache creates the user cache directory.
        boost::system::error_code error;
        fs::create_directories(path.parent_path(), error);
        open(path, false);
    }

    void setLogFilename(const CEGUI::String& filename, bool append = false) override
    {
        open(utf8_to_path(filename.c_str()), append);
    }

    void logEvent(const CEGUI::String& message, CEGUI::LoggingLevel level) override
    {
        if (level > getLoggingLevel())
            return;
        std::ostream& output = m_stream ? static_cast<std::ostream&>(m_stream) : std::cerr;
        output << message.c_str() << std::endl;
    }

private:
    void open(const fs::path& path, bool append)
    {
        if (m_stream.is_open())
            m_stream.close();
        m_stream.clear();
        // CEGUI's default logger opens narrow paths under MinGW. Boost opens
        // the native path, including non-ASCII Windows user profile names.
        m_stream.open(path, std::ios::out | (append ? std::ios::app : std::ios::trunc));
        if (!m_stream)
            std::cerr << "Could not open CEGUI log " << path_to_utf8(path)
                      << "; logging to stderr instead.\n";
    }

    boost::filesystem::ofstream m_stream;
};
}


/* *** *** *** *** *** *** *** Video class *** *** *** *** *** *** *** *** *** *** */

Video::Video(void)
{
    mp_window = new sf::RenderWindow();
    m_opengl_version = 0;

    m_double_buffer = false;

    m_rgb_size[0] = 0;
    m_rgb_size[1] = 0;
    m_rgb_size[2] = 0;

    m_default_buffer = GL_BACK;
    m_max_texture_size = 512;

    m_joy_init_failed = false;
    m_geometry_quality = Preferences::m_geometry_quality_default;
    m_texture_quality = Preferences::m_texture_quality_default;

#ifdef __unix__
    glx_context = NULL;
#endif
    m_render_thread = boost::thread();

    mp_cegui_renderer = NULL;
    mp_default_tooltip = NULL;

    m_initialised = false;
}

Video::~Video(void)
{
    Render_Finish();
    // SFML shaders must be released while the window's GL context still exists.
    Clear_Renderer_Shaders();

    if (mp_default_tooltip) {
        CEGUI::WindowManager::getSingleton().destroyWindow(mp_default_tooltip);
        CEGUI::System::getSingleton().getDefaultGUIContext().setDefaultTooltipObject(0);
        mp_default_tooltip = NULL;
    }

    CEGUI::System::destroy();
    CEGUI::OpenGLRenderer::destroy(*mp_cegui_renderer);
    mp_cegui_renderer = NULL;

    delete mp_cegui_xmlparser;
    mp_cegui_xmlparser = NULL;

    delete mp_cegui_imgcodec;
    mp_cegui_imgcodec = NULL;

    if (mp_window) {
        delete mp_window;
        mp_window = NULL;
    }
}

void Video::Init_CEGUI(void)
{
    const fs::path logpath = pResource_Manager->Get_User_CEGUI_Logfile();
    const std::string utf8_logpath = path_to_utf8(logpath);
    TSC_DEBUG_LOG("CEGUI log file is at '" << utf8_logpath << "'.\n");

    mp_cegui_logger = std::make_unique<GameGuiLogger>(logpath);

    // create CEGUI renderer and system objects
    mp_cegui_renderer = &CEGUI::OpenGLRenderer::create();
    // The title scene can leave depth and alpha tests enabled. Let CEGUI
    // disable them for the overlay and restore the scene state afterwards.
    mp_cegui_renderer->enableExtraStateSettings(true);
#ifdef CEGUI_USE_EXPAT
    mp_cegui_xmlparser = new CEGUI::ExpatParser();
#else
    mp_cegui_xmlparser = new CEGUI::LibxmlParser();
#endif
    mp_cegui_imgcodec = new CEGUI::STBImageCodec();
    CEGUI::System::create(*mp_cegui_renderer, NULL, mp_cegui_xmlparser, mp_cegui_imgcodec, NULL, "", utf8_logpath);

    // Retrieve default resource provider for the OpenGLRenderer
    CEGUI::DefaultResourceProvider* p_rp
        = static_cast<CEGUI::DefaultResourceProvider*>(CEGUI::System::getSingleton().getResourceProvider());

    // set Resource Provider directories
    p_rp->setResourceGroupDirectory("schemes", path_to_utf8(pResource_Manager->Get_Gui_Scheme_Directory()));
    p_rp->setResourceGroupDirectory("imagesets", path_to_utf8(pResource_Manager->Get_Gui_Imageset_Directory()));
    p_rp->setResourceGroupDirectory("fonts", path_to_utf8(pResource_Manager->Get_Gui_Font_Directory()));
    p_rp->setResourceGroupDirectory("looknfeels", path_to_utf8(pResource_Manager->Get_Gui_LookNFeel_Directory()));
    p_rp->setResourceGroupDirectory("layouts", path_to_utf8(pResource_Manager->Get_Gui_Layout_Directory()));
    p_rp->setResourceGroupDirectory("xmlschemas", path_to_utf8(pResource_Manager->Get_Gui_XmlSchema_Directory()));
    // These resource groups are used for displaying the editor images.
    p_rp->setResourceGroupDirectory("ingame-images", path_to_utf8(pResource_Manager->Get_Game_Pixmaps_Directory()));
    p_rp->setResourceGroupDirectory("cache-images", path_to_utf8(pResource_Manager->Get_User_Pixmaps_Directory()));
    // This group is for using the background images in the editor's background tab's preview
    p_rp->setResourceGroupDirectory("backgrounds", path_to_utf8(pResource_Manager->Get_Game_Pixmaps_Directory() / "game" / "background"));

    // set the default resource groups to be used
    CEGUI::Scheme::setDefaultResourceGroup("schemes");
    CEGUI::ImageManager::setImagesetDefaultResourceGroup("imagesets");
    CEGUI::Font::setDefaultResourceGroup("fonts");
    CEGUI::WidgetLookManager::setDefaultResourceGroup("looknfeels");
    CEGUI::WindowManager::setDefaultResourceGroup("layouts");

    // For those XML parsers CEGUI wants to to XML validation with
    CEGUI::XMLParser* p_parser = CEGUI::System::getSingleton().getXMLParser();
    if (p_parser->isPropertyPresent("SchemaDefaultResourceGroup")) {
        p_parser->setProperty("SchemaDefaultResourceGroup", "xmlschemas");
    }

    // Load our CEGUI theme
    CEGUI::SchemeManager::getSingleton().createFromFile("TSCLook256.scheme");

    // Have CEGUI draw a mouse cursor
    CEGUI::GUIContext& gui_context = CEGUI::System::getSingleton().getDefaultGUIContext();
    gui_context.setDefaultFont("Ubuntu");
    if (I18N_Get_Locale() == "zh_TW") {
        if (auto* font = Traditional_Chinese_Font())
            gui_context.setDefaultFont(font);
        else {
            cerr << "No Traditional Chinese font available. Using English for this session." << endl;
            I18N_Set_Language("en");
            I18N_Init();
        }
    }
    gui_context.getMouseCursor().setDefaultImage("TSCLook256/MouseArrow");

    // set initial mouse position
    sf::Vector2i mousepos = sf::Mouse::getPosition(*pVideo->mp_window);
    CEGUI::MouseCursor::setInitialMousePosition(CEGUI::Vector2f(mousepos.x, mousepos.y));

    // Create the invisible root window
    CEGUI::Window* p_rootwindow = CEGUI::WindowManager::getSingleton().createWindow("DefaultWindow", "root");
    p_rootwindow->setMousePassThroughEnabled(true); // Ensure CEGUI doesn't eat mouse events not hitting any CEGUI window (return value of injector function)
    gui_context.setRootWindow(p_rootwindow);

    // Create default tooltip widget (see http://static.cegui.org.uk/docs/0.8.7/classCEGUI_1_1Tooltip.html#details),
    // where CEGUI::System::setTooltip() has been renamed to CEGUI::GUIContext::setDefaultTooltipObject()
    // (documentation bug).
    mp_default_tooltip = static_cast<CEGUI::Tooltip*>(CEGUI::WindowManager::getSingleton().createWindow("TSCLook256/Tooltip", "default_tooltip"));
    gui_context.setDefaultTooltipObject(mp_default_tooltip);
}

void Video::Init_Video(bool reload_textures_from_file /* = false */, bool use_preferences /* = true */)
{
    Render_Finish();

    sf::VideoMode videomode(sf::Vector2u(800, 600)); // defaults (width, height)
    sf::VideoMode desktopmode(sf::VideoMode::getDesktopMode());
    if (use_preferences) {
        videomode.size.x        = pPreferences->m_video_screen_w;
        videomode.size.y       = pPreferences->m_video_screen_h;
        videomode.bitsPerPixel = pPreferences->m_video_screen_bpp;

        // Emulate old SDL behaviour for user preferences of value 0
        if (videomode.size.x == 0)
            videomode.size.x = desktopmode.size.x;
        if (videomode.size.y == 0)
            videomode.size.y = desktopmode.size.y;
    }

    const auto& replay = Get_Level_Replay();
    const auto video_size = replay.Requested_Video_Size();
    if (video_size)
        videomode.size = *video_size;
    bool fullscreen = !video_size && pPreferences->m_video_fullscreen;
    // A window can have dimensions that are unavailable as a fullscreen display mode.
    if (fullscreen && !videomode.isValid()) {
        cerr << "Warning : Video Resolution " << videomode.size.x << "x" << videomode.size.y
             << " is not supported in fullscreen mode." << endl;

        const auto& modes = sf::VideoMode::getFullscreenModes();
        if (modes.empty()) {
            fullscreen = false;
            videomode = sf::VideoMode({800, 600});
        }
        else {
            // Keep the requested resolution if only its colour depth was unsupported.
            const auto same_size = std::find_if(modes.begin(), modes.end(), [&](const sf::VideoMode& mode) {
                return mode.size == videomode.size;
            });
            if (same_size != modes.end())
                videomode = *same_size;
            else
                videomode = desktopmode.isValid() ? desktopmode : modes.front();
        }

        if (use_preferences) {
            pPreferences->m_video_fullscreen = fullscreen;
            pPreferences->m_video_screen_w = videomode.size.x;
            pPreferences->m_video_screen_h = videomode.size.y;
            pPreferences->m_video_screen_bpp = videomode.bitsPerPixel;
        }
    }

    const uint32_t style = replay.Exporting_Video() ? sf::Style::Titlebar | sf::Style::Close : sf::Style::Default;
    sf::State state = fullscreen ? sf::State::Fullscreen : sf::State::Windowed;

    if (m_initialised) {
        // Read textures and release framebuffer objects in the context that owns them.
        Loading_Screen_Init();
        pImage_Manager->Grab_Textures(reload_textures_from_file, true);
        Loading_Screen_Exit();

        mp_cegui_renderer->grabTextures();
        pImage_Manager->Delete_Hardware_Textures();
    }

    mp_window->create(videomode, CAPTION, style, state);
    mp_window->setMouseCursorVisible(false);

    if (use_preferences && pPreferences->m_video_vsync) {
        mp_window->setVerticalSyncEnabled(true);
    }

    // TODO: Icon? Icon is available as pResource_Manager->Get_Game_Icon("window_icon.png");

    // For backward compatibility with old SDL. SFML is always
    // double-buffered.
    m_double_buffer = true;

    // remember default buffer
    glGetIntegerv(GL_DRAW_BUFFER, &m_default_buffer);
    // get maximum texture size
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &m_max_texture_size);

#if defined(__unix__) && !defined(__APPLE__)
    // get context
    glx_context = glXGetCurrentContext();
#endif

    // initialize opengl
    Init_OpenGL();

    // if reinitialization
    if (m_initialised) {
        // reset highest texture id
        pImage_Manager->m_high_texture_id = 0;

        /* restore GUI textures
         * must be the first CEGUI call after the grabTextures function
        */
        mp_cegui_renderer->restoreTextures();

        // Send the actual content size to CEGUI, including window-manager adjustments.
        const auto size = mp_window->getSize();
        CEGUI::System::getSingleton().notifyDisplaySizeChanged(
            CEGUI::Sizef(static_cast<float>(size.x), static_cast<float>(size.y)));

        Loading_Screen_Init();

        // initialize new image cache
        if (reload_textures_from_file) {
            Init_Image_Cache(false);
        }

        // restore textures
        pImage_Manager->Restore_Textures(true);

        // Tell the HUD about the size change so it can adapt
        gp_hud->Screen_Size_Changed();

        Loading_Screen_Exit();
    }
    // finishing first initialization
    else {
        // get opengl version
        std::string version_str = reinterpret_cast<const char*>(glGetString(GL_VERSION));
        // erase everything after X.X
        version_str.erase(3);

        m_opengl_version = string_to_float(version_str);

        // if below optimal version
        if (m_opengl_version < 1.4f) {
            if (m_opengl_version >= 1.3f) {
                cout << "Info : OpenGL Version " << fixed << setprecision(1) << m_opengl_version << " is below the optimal version 1.4 and higher" << endl;

                //Restore cout format settings (so that we don't change them for the entire game)
                cout.unsetf(ios::fixed);
                cout << setprecision(6); //6 is the default in C++
            }
            else {
                cerr << "Warning : OpenGL Version " << fixed << setprecision(1) << m_opengl_version << " is below version 1.3" << endl;

                //Restore cerr format settings
                cerr.unsetf(ios::fixed);
                cerr << setprecision(6);
            }

        }

        // Init CEGUI
        Init_CEGUI();

        // On game startup, Loading_Screen_Init() etc. are called from
        // the Init_Game() function. Only on recreation (see above) they're
        // called from here.
        // TODO: That's bad code design.

        m_initialised = true;
    }
}

void Video::Init_OpenGL(void)
{
    Update_Render_Size(mp_window->getSize());

    // set the smooth shading model
    glShadeModel(GL_SMOOTH);

    // set clear color to black
    glClearColor(0, 0, 0, 1);

    // Z-Buffer
    glEnable(GL_DEPTH_TEST);

    // Depth function
    glDepthFunc(GL_LEQUAL);
    // Depth Buffer Setup
    glClearDepth(1);

    // Blending
    glEnable(GL_BLEND);
    // Blending function
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Alpha
    glEnable(GL_ALPHA_TEST);
    // Alpha function
    glAlphaFunc(GL_GREATER, 0.01f);

    // Geometry
    Init_Geometry();
    // texture detail
    Init_Texture_Detail();

    // clear screen
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Swap buffers
    mp_window->display();
}

void Video::Init_Geometry(void)
{
    Render_Finish();

    // Geometry Anti-Aliasing
    if (m_geometry_quality > 0.5f) {
        // Point
        glEnable(GL_POINT_SMOOTH);
        glHint(GL_POINT_SMOOTH_HINT, GL_NICEST);
        // Line
        glEnable(GL_LINE_SMOOTH);
        glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);
        // Polygon - does not display correctly with open source ATi drivers ( 18.2.2008 )
        //glEnable( GL_POLYGON_SMOOTH );
        // Geforce 4 440 MX hangs if enabled
        //glHint( GL_POLYGON_SMOOTH_HINT, GL_NICEST );
    }
    else {
        // Point
        glEnable(GL_POINT_SMOOTH);
        glHint(GL_POINT_SMOOTH_HINT, GL_FASTEST);
        // Line
        glEnable(GL_LINE_SMOOTH);
        glHint(GL_LINE_SMOOTH_HINT, GL_FASTEST);
    }

    /* Perspective Correction
     * The quality of color, texture coordinate, and fog coordinate interpolation
    */
    if (m_geometry_quality > 0.25f) {
        // high quality
        glHint(GL_PERSPECTIVE_CORRECTION_HINT, GL_NICEST);
    }
    else {
        // low quality
        glHint(GL_PERSPECTIVE_CORRECTION_HINT, GL_FASTEST);
    }
}

void Video::Init_Texture_Detail(void)
{
    Render_Finish();

    /* filter quality of generated mipmap images
     * only available if OpenGL version is 1.4 or greater
    */
    if (m_opengl_version >= 1.4f) {
        if (m_texture_quality > 0.2f) {
            glHint(GL_GENERATE_MIPMAP_HINT, GL_NICEST);
        }
        else {
            glHint(GL_GENERATE_MIPMAP_HINT, GL_FASTEST);
        }
    }
}

void Video::Update_Render_Size(sf::Vector2u size)
{
    // viewport should cover the whole screen
    glViewport(0, 0, size.x, size.y);

    // select the projection matrix
    glMatrixMode(GL_PROJECTION);
    // clear it
    glLoadIdentity();
    // Set up the orthographic projection matrix
    glOrtho(0, static_cast<float>(size.x), static_cast<float>(size.y), 0, -1, 1);

    // select the model-view matrix
    glMatrixMode(GL_MODELVIEW);
    // clear it
    glLoadIdentity();

    // Use the same dimensions for rendering and window-relative input.
    global_upscalex = static_cast<float>(size.x) / game_res_w;
    global_upscaley = static_cast<float>(size.y) / game_res_h;
    m_window_to_game_scale.x = static_cast<float>(game_res_w) / size.x;
    m_window_to_game_scale.y = static_cast<float>(game_res_h) / size.y;
}

void Video::Window_Resized(sf::Vector2u size)
{
    if (size.x == 0 || size.y == 0)
        return;

    Render_Finish();
    Update_Render_Size(size);
    if (auto* gui = CEGUI::System::getSingletonPtr())
        gui->notifyDisplaySizeChanged(CEGUI::Sizef(static_cast<float>(size.x), static_cast<float>(size.y)));
    if (gp_hud)
        gp_hud->Screen_Size_Changed();
}

sf::Vector2f Video::Window_To_Game(sf::Vector2f position) const
{
    return {Window_To_Game_Width(position.x), position.y * m_window_to_game_scale.y};
}

float Video::Window_To_Game_Width(float width) const
{
    return width * m_window_to_game_scale.x;
}

/**
 * Select the cache directory for this resolution. An explicit rebuild
 * precomputes the downscaled images and runs while the loading screen is active,
 * i.e. the caller must make sure to have called Loading_Screen_Init()
 * prior to this function and has to call Loading_Screen_Exit() when
 * he is done with this function (and everything else he wants to
 * do while the loading screen is active).
 *
 * \param recreate
 * If this is true (it's false by default), recreate the image cache even
 * if it already exists.
 */
void Video::Init_Image_Cache(bool recreate /* = false */)
{
    m_imgcache_dir.clear();
    if (!pPreferences->m_image_cache_enabled)
        return;

    const auto cache_root = pResource_Manager->Get_User_Imgcache_Directory();
    const auto imgcache_dir_active = pResource_Manager->Get_User_Pixmaps_Directory();
    boost::system::error_code error;

    if ((recreate || pPreferences->m_game_version != tsc_version) &&
        fs::is_directory(cache_root, error)) {
        fs::remove_all(cache_root, error);
        if (error) {
            cerr << "Warning: Could not remove the old image cache: " << error.message() << endl;
            return;
        }
    }

    const bool cache_available = fs::is_directory(imgcache_dir_active, error);
    if (!cache_available) {
        fs::create_directories(imgcache_dir_active / utf8_to_path(GAME_PIXMAPS_DIR), error);
        if (error) {
            cerr << "Warning: Could not create the image cache: " << error.message() << endl;
            return;
        }
    }

    // Normal startup creates entries only as textures are requested.
    if (cache_available || !recreate) {
        m_imgcache_dir = imgcache_dir_active;
        return;
    }

    // texture detail should be maximum for caching
    float real_texture_detail = m_texture_quality;
    m_texture_quality = 1;

    // set loading screen text
    Loading_Screen_Draw_Text(_("Caching Images"));

    // Resolve the PNG spelling just as ordinary texture loading does.
    std::set<fs::path> image_files;
    for (auto filename : Get_Directory_Files(pResource_Manager->Get_Game_Pixmaps_Directory())) {
        if (Lowercase_File_Extension(filename) == ".settings")
            image_files.insert(Find_File_With_Extension(filename, ".png"));
    }

    unsigned int loaded_files = 0;
    const auto file_count = image_files.size();

    // Update progress for every entry, including ones that cannot be cached.
    for (const auto& filename : image_files) {
        if (loaded_files != 0) {
            Loading_Screen_Set_Progress(static_cast<float>(loaded_files) / static_cast<float>(file_count));
            Loading_Screen_Draw();
        }
        ++loaded_files;
        // Use the same PNG cache key as ordinary texture loading.
        const auto cache_filename = Image_Cache_Path(filename, imgcache_dir_active);
        if (cache_filename.empty())
            continue;

        // load software image
        SoftwareImage software_image = Load_Image(filename);
        sf::Image* p_sf_image = software_image.m_sf_image;
        const std::unique_ptr<ImageSettingsData> settings(software_image.m_settings);

        // failed to load image
        if (!p_sf_image) {
            continue;
        }

        /* don't cache if no image settings or images without the width and height set
         * as there is currently no support to get the old and real image size
         * and thus the scaled down (cached) image size is used which is wrong
        */
        if (!settings || !settings->m_width || !settings->m_height) {
            if (settings) {
                TSC_DEBUG_LOG("Info : " << cache_filename
                              << " has no image settings image size set and will not get cached\n");
            }
            else {
                TSC_DEBUG_LOG("Info : " << cache_filename
                              << " has no image settings and will not get cached\n");
            }
            delete p_sf_image;
            continue;
        }

        // create final image
        p_sf_image = Convert_To_Final_Software_Image(p_sf_image);
        if (!p_sf_image)
            continue;

        // get final size for this resolution
        SizeInt size = settings->Get_Surface_Size(p_sf_image);
        int new_width = size.m_width;
        int new_height = size.m_height;

        // apply maximum texture size
        Apply_Max_Texture_Size(new_width, new_height);

        // does not need to be downsampled
        if (new_width >= p_sf_image->getSize().x && new_height >= p_sf_image->getSize().y) {
            delete p_sf_image;
            p_sf_image = NULL;
            continue;
        }

        // SFML returns four one-byte channels per pixel, in RGBA order.
        constexpr std::size_t image_bpp = 4;
        std::vector<unsigned char> image_downsampled(static_cast<std::size_t>(new_width) * new_height * image_bpp);
        bool downsampled = Resize_Image(p_sf_image->getPixelsPtr(), p_sf_image->getSize().x,
                                        p_sf_image->getSize().y, image_downsampled.data(),
                                        new_width, new_height);

        delete p_sf_image;

        if (downsampled && !software_image.m_used_fallback) {
            fs::create_directories(cache_filename.parent_path(), error);
            if (!error)
                Save_Surface(cache_filename, image_downsampled.data(), new_width, new_height, image_bpp);
        }
    }
    Loading_Screen_Set_Progress(1.0f);
    Loading_Screen_Draw();

    // set back texture detail
    m_texture_quality = real_texture_detail;
    // set directory after surfaces got loaded from Load_GL_Surface()
    m_imgcache_dir = imgcache_dir_active;
}

int Video::Test_Video(int width, int height, int bpp, int flags /* = 0 */) const
{
    return sf::VideoMode(sf::Vector2u(width, height)).isValid();
}

vector<SizeInt> Video::Get_Supported_Resolutions(int flags /* = 0 */) const
{
    vector<SizeInt> valid_resolutions;

    const std::vector<sf::VideoMode>& valid_modes = sf::VideoMode::getFullscreenModes();

    if (valid_modes.empty()) {
        valid_resolutions.push_back(SizeInt(2048, 1536));
        valid_resolutions.push_back(SizeInt(1600, 1200));
        valid_resolutions.push_back(SizeInt(1280, 1024));
        valid_resolutions.push_back(SizeInt(1024, 768));
        valid_resolutions.push_back(SizeInt(800, 600));
        valid_resolutions.push_back(SizeInt(640, 480));
    }
    else {
        std::vector<sf::VideoMode>::const_iterator iter;
        for(iter=valid_modes.begin(); iter != valid_modes.end(); iter++) {
            valid_resolutions.push_back(SizeInt((*iter).size.x, (*iter).size.y));
        }
    }

    return valid_resolutions;
}

void Video::Make_GL_Context_Current(void)
{
// Not ported to SFML yet, because unused function
// Part of the unfinished separate rendering thread implementation in TSC
// (TSC_RENDER_THREAD_TEST macro).
    throw(std::runtime_error("Make_GL_Context_Current() not implemented"));

// scoped context lock here
//#ifdef _WIN32
//    if (wglGetCurrentContext() != wm_info.hglrc) {
//        wglMakeCurrent(GetDC(wm_info.window), wm_info.hglrc);
//    }
//#elif __unix__
//    if (glx_context != NULL) {
//        glXMakeCurrent(wm_info.info.x11.gfxdisplay, wm_info.info.x11.window, glx_context);
//    }
//#elif __APPLE__
//    // party time
//#endif
}

void Video::Make_GL_Context_Inactive(void)
{
#ifdef _WIN32
    wglMakeCurrent(NULL, NULL);
#elif __unix__
    // OLD glXMakeCurrent(wm_info.info.x11.gfxdisplay, None, NULL);
#elif __APPLE__
    // party time
#endif
}

void Video::Render_From_Thread(void)
{
    Make_GL_Context_Current();

    pRenderer_current->Render();
    // under linux with sofware mesa 7.9 it only showed the rendered output with SDL_GL_SwapBuffers()

    // update performance timer
    //pFramerate->m_perf_timer[PERF_RENDER_GAME]->Update();

    Make_GL_Context_Inactive();
}

void Video::Render_Split_View(bool right)
{
    const auto size = mp_window->getSize();
    const int left_width = size.x / 2;
    const int width = right ? size.x - left_width : left_width;
    if (width <= 0 || !size.y)
        return;

    const int x = right ? left_width : 0;
    const int crop = (size.x - width) / 2;
    glPushAttrib(GL_VIEWPORT_BIT | GL_SCISSOR_BIT | GL_COLOR_BUFFER_BIT);
    // Keep the full-size projection, including shaders that write clip coordinates.
    glViewport(x - crop, 0, size.x, size.y);
    glEnable(GL_SCISSOR_TEST);
    glScissor(x, 0, width, size.y);
    pRenderer->Render();

    // Draw over both finished views, before the shared HUD and menus.
    if (right && left_width > 0) {
        const int half_line = std::min(left_width, std::max(2, left_width / 400));
        glEnable(GL_SCISSOR_TEST);
        glScissor(left_width - half_line, 0, 2 * half_line, size.y);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    glPopAttrib();
}

void Video::Render(bool threaded /* = false */)
{
    Render_Finish();

    if (threaded) {
        CEGUI::System::getSingleton().renderAllGUIContexts();

        // update performance timer
        pFramerate->m_perf_timer[PERF_RENDER_GUI]->Update();

        mp_window->display();

        // update performance timer
        pFramerate->m_perf_timer[PERF_RENDER_BUFFER]->Update();

        // switch active renderer
        RenderQueue* new_render = pRenderer;
        pRenderer = pRenderer_current;
        pRenderer_current = new_render;

        // move objects that should render more than once
        if (!pRenderer->m_render_data.empty()) {
            pRenderer_current->m_render_data.insert(pRenderer_current->m_render_data.begin(), pRenderer->m_render_data.begin(), pRenderer->m_render_data.end());
            pRenderer->m_render_data.clear();
        }

        // make main thread inactive
        Make_GL_Context_Inactive();
        // start render thread
        m_render_thread = boost::thread(&Video::Render_From_Thread, this);
    }
    // single thread mode
    else {
        pRenderer->Render();

        // update performance timer
        pFramerate->m_perf_timer[PERF_RENDER_GAME]->Update();

        // Render GUI after everything else, i.e. on top of everything
        CEGUI::System::getSingleton().renderAllGUIContexts();

        // update performance timer
        pFramerate->m_perf_timer[PERF_RENDER_GUI]->Update();

        auto& replay = Get_Level_Replay();
        if (replay.Has_Video_Frame()) {
            const auto size = mp_window->getSize();
            std::vector<std::uint8_t> rgb(static_cast<std::size_t>(size.x) * size.y * 3);
            // Capture the rendered back buffer before display swaps it.
            GLint previous_alignment;
            GLint previous_buffer;
            glGetIntegerv(GL_PACK_ALIGNMENT, &previous_alignment);
            glGetIntegerv(GL_READ_BUFFER, &previous_buffer);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadBuffer(GL_BACK);
            glReadPixels(0, 0, size.x, size.y, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
            glReadBuffer(previous_buffer);
            glPixelStorei(GL_PACK_ALIGNMENT, previous_alignment);
            replay.Write_Video_Frame(size.x, size.y, rgb.data());
        }

        mp_window->display();

        // update performance timer
        pFramerate->m_perf_timer[PERF_RENDER_BUFFER]->Update();
    }
}

void Video::Render_Finish(void)
{
#ifndef TSC_RENDER_THREAD_TEST
    return;
#endif
    if (m_render_thread.joinable()) {
        m_render_thread.join();
    }

    // todo : use opengl in only one thread
    Make_GL_Context_Current();
}

void Video::Toggle_Fullscreen(void)
{
    Render_Finish();

    // toggle fullscreen
    pPreferences->m_video_fullscreen = !pPreferences->m_video_fullscreen;

    // save clear color
    GLclampf clear_color[4];
    glGetFloatv(GL_COLOR_CLEAR_VALUE, clear_color);

    // Video must be reinitialized
    Init_Video();

    // set back clear color
    glClearColor(clear_color[0], clear_color[1], clear_color[2], clear_color[3]);
}

GLSurface* Video::Get_Surface(fs::path filename, bool print_errors /* = true */)
{
    // Keep traditional .settings requests on the same cache key as their PNG.
    // Other spellings name an explicit sidecar and keep that path for loading.
    if (filename.extension() == fs::path(".settings"))
        filename.replace_extension(".png");

    // pixmaps dir must be given
    if (!filename.is_absolute()) {
        filename = pResource_Manager->Get_Game_Pixmaps_Directory() / filename;
    }

    // check if already loaded
    GLSurface* image = pImage_Manager->Get_Pointer(filename);
    // already loaded
    if (image) {
        return image;
    }

    // load new image
    image = Load_GL_Surface(filename, true, print_errors);
    // add new image
    if (image) {
        pImage_Manager->Add(image);
    }

    return image;
}

fs::path Video::Image_Cache_Path(const fs::path& filename, const fs::path& cache_dir) const
{
    if (cache_dir.empty())
        return {};

    const std::filesystem::path source(filename.native());
    const std::filesystem::path game_data(pResource_Manager->Get_Game_Data_Directory().native());

    // If the source cannot be resolved within the game data, load it without caching.
    std::error_code error;
    const auto resolved = std::filesystem::relative(source, game_data, error);
    if (error || resolved.empty() || resolved.is_absolute() || *resolved.begin() == "..")
        return {};

    // Use the requested name for the cache because linked PNGs can have different sidecars.
    const std::filesystem::path parent("..");
    if (std::find(source.begin(), source.end(), parent) != source.end())
        return {};
    const auto key = source.lexically_normal().lexically_relative(game_data.lexically_normal());
    if (key.empty() || key.is_absolute() || *key.begin() == parent)
        return {};

    return cache_dir / fs::path(key.native());
}

Video::SoftwareImage Video::Load_Image(boost::filesystem::path filename, bool load_settings /* = true */, bool print_errors /* = true */) const
{
    // pixmaps dir must be given
    if (!filename.is_absolute()) {
        filename = fs::absolute(filename, pResource_Manager->Get_Game_Pixmaps_Directory());
    }

    SoftwareImage software_image = SoftwareImage();
    sf::Image* p_sf_image = new sf::Image();
    bool successfully_loaded = false;
    ImageSettingsData* settings = NULL;
    const bool explicit_settings = Lowercase_File_Extension(filename) == ".settings";
    auto settings_file = filename;
    fs::path final_png_path;

    // Broken links and inaccessible paths should follow the same fallback
    // path as missing artwork instead of throwing from a filesystem probe.
    const auto is_regular_candidate = [](const fs::path& path) {
        boost::system::error_code error;
        return fs::is_regular_file(path, error) && !error;
    };

    const auto png_for_path = [&](const fs::path& path) {
        const auto extension = Lowercase_File_Extension(path);
        if (extension == ".settings" ||
            ((extension.empty() || extension == ".png") && !is_regular_candidate(path)))
            return Find_File_With_Extension(path, ".png");
        return path;
    };

    filename = png_for_path(filename);
    fs::path source_png = filename;
    fs::path installed_base_png;
    if (load_settings) {
        settings_file = Find_File_With_Extension(settings_file, ".settings");

        if (is_regular_candidate(settings_file)) {
            settings = pSettingsParser->Get(settings_file);
            if (!settings->m_base.empty()) {
                source_png = png_for_path(fs::absolute(settings->m_base, settings->m_base_dir));
                if (!settings->m_base.is_absolute()) {
                    installed_base_png = png_for_path(fs::absolute(settings->m_base, pResource_Manager->Get_Game_Pixmaps_Directory()));
                    if (!is_regular_candidate(source_png))
                        source_png = installed_base_png;
                }
            }

            // The cache is generated only for images under the game data directory.
            if (!explicit_settings)
                software_image.m_cache_png_path = Image_Cache_Path(filename, m_imgcache_dir);
            const auto& cached_png = software_image.m_cache_png_path;
            if (!cached_png.empty() && is_regular_candidate(source_png)) {
                // Keep subsecond timestamps so a quick source or sidecar edit
                // invalidates a cache entry written in the same second.
                std::error_code cache_error;
                std::error_code source_error;
                const auto cached_time = std::filesystem::last_write_time(cached_png.native(), cache_error);
                const auto source_time = std::filesystem::last_write_time(source_png.native(), source_error);
                const auto cache_covers_settings = [&](const fs::path& dependency) {
                    std::error_code error;
                    const auto settings_time = std::filesystem::last_write_time(dependency.native(), error);
                    return !error && cached_time > settings_time;
                };
                if (!cache_error && !source_error && cached_time > source_time &&
                    std::all_of(settings->m_dependencies.begin(), settings->m_dependencies.end(), cache_covers_settings) &&
                    is_regular_candidate(cached_png)) {
                    successfully_loaded = p_sf_image->loadFromFile(std::filesystem::path(cached_png.native()));
                    if (successfully_loaded) {
                        final_png_path = cached_png;
                        software_image.m_from_cache = true;
                    }
                }
            }
        }
    }

    const auto decode_png = [&](const fs::path& path) {
        if (!is_regular_candidate(path) || !p_sf_image->loadFromFile(std::filesystem::path(path.native())))
            return false;
        final_png_path = path;
        return true;
    };

    // A missing, outdated or unreadable cache entry must not hide valid artwork.
    if (!successfully_loaded)
        successfully_loaded = decode_png(source_png);

    // Try the installed base if the local base exists but cannot be decoded.
    if (!successfully_loaded && !installed_base_png.empty() && installed_base_png != source_png) {
        successfully_loaded = decode_png(installed_base_png);
        software_image.m_used_fallback = successfully_loaded;
    }

    // Keep the sprite's own artwork and settings if the optional base cannot be decoded.
    if (!successfully_loaded && filename != source_png && filename != installed_base_png) {
        successfully_loaded = decode_png(filename);
        software_image.m_used_fallback = successfully_loaded;
    }

    if (!successfully_loaded) {
        if (settings) {
            delete settings;
            settings = NULL;
        }

        if (print_errors) {
            cerr << "Error loading image : " << path_to_utf8(filename) << endl << endl;
        }

        delete p_sf_image;
        return software_image;
    }

    software_image.m_sf_image = p_sf_image;
    software_image.m_settings = settings;
    software_image.m_real_png_path = final_png_path;
    return software_image;
}

GLSurface* Video::Load_GL_Surface(boost::filesystem::path filename, bool use_settings /* = true */, bool print_errors /* = true */)
{
    // pixmaps dir must be given
    if (!filename.is_absolute()) {
        filename = fs::absolute(filename, pResource_Manager->Get_Game_Pixmaps_Directory());
    }

    // load software image
    SoftwareImage software_image = Load_Image(filename, use_settings, print_errors);
    sf::Image* p_sf_image = software_image.m_sf_image;
    ImageSettingsData* settings = software_image.m_settings;

    // final surface
    GLSurface* image = NULL;

    // with settings
    if (settings) {
        // get the size
        SizeInt size = settings->Get_Surface_Size(p_sf_image);
        Apply_Max_Texture_Size(size.m_width, size.m_height);
        // get basic settings surface
        fs::path cache_path;
        // Very low quality may shrink textures further. Preserve the cache
        // at the standard size so other quality settings can reuse it.
        if (!software_image.m_used_fallback && settings->m_width > 0 &&
            settings->m_height > 0 && m_texture_quality >= 0.25f) {
            cache_path = software_image.m_cache_png_path;
            if (software_image.m_real_png_path == cache_path)
                cache_path.clear();
        }
        image = Create_Texture(p_sf_image, settings->m_mipmap, size.m_width, size.m_height, cache_path, software_image.m_from_cache);
        // apply settings
        settings->Apply(image);
        delete settings;
    }
    // without settings
    else {
        image = Create_Texture(p_sf_image);
    }
    // set filenames
    if (image) {
        image->m_path = filename;
        image->m_real_png_path = software_image.m_real_png_path;
    }
    // print error
    else if (print_errors) {
        cerr << "Error loading GL surface image" << endl;
    }

    return image;
}

/**
 * OpenGL only understands textures whose edges each have a length
 * that is a power of 2. This function ensures that our images fulfill
 * this requirement; if they don’t already have such edges, `p_sf_image'
 * is expanded to a size that fits the power-of-2 rule; the newly created
 * pixels are set to transparency.
 */
sf::Image* Video::Convert_To_Final_Software_Image(sf::Image* p_sf_image) const
{
    // get power of two size
    sf::Vector2u cursize = p_sf_image->getSize();
    const unsigned int width = Get_Power_of_2(cursize.x);
    const unsigned int height = Get_Power_of_2(cursize.y);

    // if it needs to be changed
    if (width != cursize.x || height != cursize.y) {
        // create power of 2 surface
        sf::Image* new_image = new sf::Image();
        new_image->resize(sf::Vector2u(width, height), sf::Color::Transparent);
        // copy over the old image into the new one (i.e., blit it onto it)
        if (!new_image->copy(*p_sf_image, {0, 0})) {
            cerr << "Error copying image into padded texture" << endl;
            delete new_image;
            delete p_sf_image;
            return nullptr;
        }
        // delete original surface
        delete p_sf_image;
        // set new surface
        p_sf_image = new_image;
    }

    return p_sf_image;
}

GLSurface* Video::Create_Texture(sf::Image* p_sf_image, bool mipmap /* = false */, unsigned int force_width /* = 0 */, unsigned int force_height /* = 0 */, const fs::path& cache_path, bool from_cache) const
{
    if (!p_sf_image) {
        return NULL;
    }

    // Cache entries have already been padded and resized for upload.
    if (!from_cache) {
        p_sf_image = Convert_To_Final_Software_Image(p_sf_image);
        if (!p_sf_image)
            return nullptr;
    }

    /* todo : Make this a render request because it forces an early thread render finish as opengl commands are used directly.
     * Reduces performance if the render thread is on. It's usually called from the text rendering in cTimeDisplay::Update.
    */
    pVideo->Render_Finish();

    // create one texture
    GLuint image_num = 0;
    glGenTextures(1, &image_num);

    // if image id is 0 it failed
    if (!image_num) {
        cerr << "Error : GL image generation failed" << endl;
        delete p_sf_image;
        return NULL;
    }

    // set highest texture id
    if (pImage_Manager->m_high_texture_id < image_num) {
        pImage_Manager->m_high_texture_id = image_num;
    }

    int width = p_sf_image->getSize().x;
    int height = p_sf_image->getSize().y;

    // forced size is set
    if (force_width > 0 && force_height > 0) {
        // get power of two size
        force_width = Get_Power_of_2(force_width);
        force_height = Get_Power_of_2(force_height);

        // apply forced size
        if (force_width != width || force_height != height) {
            width = force_width;
            height = force_height;
        }
    }

    // texture size
    int texture_width = width;
    int texture_height = height;
    // check if the image size is greater than the maximum texture size
    Apply_Max_Texture_Size(texture_width, texture_height);

    // scale to new size
    if (texture_width != p_sf_image->getSize().x || texture_height != p_sf_image->getSize().y) {
        // SFML stores four one-byte channels per pixel.
        constexpr std::size_t rgba_channels = 4;
        std::vector<unsigned char> new_pixels(static_cast<std::size_t>(texture_width) * texture_height * rgba_channels);
        Resize_Image(p_sf_image->getPixelsPtr(), p_sf_image->getSize().x, p_sf_image->getSize().y,
                     new_pixels.data(), texture_width, texture_height);

        sf::Image* p_new_image = new sf::Image();
        p_new_image->resize(sf::Vector2u(texture_width, texture_height), new_pixels.data());

        delete p_sf_image;
        p_sf_image = p_new_image;

        if (!cache_path.empty()) {
            boost::system::error_code error;
            fs::create_directories(cache_path.parent_path(), error);
            if (!error) {
                // Publish a complete PNG so another process cannot read a
                // partially written entry.
                const auto temporary = cache_path.parent_path() / fs::unique_path("texture-%%%%%%%%.png", error);
                if (!error) {
                    if (p_sf_image->saveToFile(std::filesystem::path(temporary.native())))
                        fs::rename(temporary, cache_path, error);
                    fs::remove(temporary, error);
                }
            }
        }
    }

    // use the generated texture
    glBindTexture(GL_TEXTURE_2D, image_num);

    // set texture wrap modes which control how to interpret texture coordinates
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    // set texture magnification function
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // upload to OpenGL texture
    Create_GL_Texture(texture_width, texture_height, p_sf_image->getPixelsPtr(), mipmap);

    // unset pixel store mode
    // OLD (see corresponding call further above) glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);

    delete p_sf_image;

    // create OpenGL surface class
    GLSurface* image = new GLSurface();
    image->m_image = image_num;
    image->m_tex_w = texture_width;
    image->m_tex_h = texture_height;
    image->m_start_w = static_cast<float>(width);
    image->m_start_h = static_cast<float>(height);
    image->m_w = image->m_start_w;
    image->m_h = image->m_start_h;
    image->m_col_w = image->m_w;
    image->m_col_h = image->m_h;

    // if debug build check for errors
#ifdef _DEBUG
    // glGetError only saves one error flag
    GLenum error = glGetError();

    if (error != GL_NO_ERROR) {
        cerr << "CreateTexture : GL Error found : " << gluErrorString(error) << endl;
    }
#endif

    return image;
}

void Video::Create_GL_Texture(unsigned int width, unsigned int height, const void* pixels, bool mipmap /* = false */) const
{
    // unsigned byte is an unsigned 8-bit integer (1 byte)
    // create mipmaps
    if (mipmap) {
        // enable mipmap filter
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);

        // if OpenGL 1.4 or higher
        if (m_opengl_version >= 1.4f) {
            // use glTexImage2D to create Mipmaps
            glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, 1);
            // copy the software bitmap into the opengl texture
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        }
        // OpenGL below 1.4
        else {
            // use glu to create Mipmaps
            gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGBA, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        }
    }
    // no mipmaps
    else {
        // default texture minifying function
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        // copy the software bitmap into the opengl texture
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    }
}

Color Video::Get_Pixel(int x, int y) const
{
    GLubyte* pixel = new GLubyte[3];
    // read it. The same GL_PACK_ALIGNMENT trap as in Save_Screenshot, and a
    // single pixel is the worst case for it: one RGB row is 3 bytes, the
    // default alignment of 4 rounds that up to 4, and the fourth byte lands
    // one past the end of this buffer.
    GLint old_pack_alignment = 4;
    glGetIntegerv(GL_PACK_ALIGNMENT, &old_pack_alignment);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(x, y, 1, 1, GL_RGB, GL_UNSIGNED_BYTE, pixel);
    glPixelStorei(GL_PACK_ALIGNMENT, old_pack_alignment);

    // convert to color
    Color color = Color(pixel[0], pixel[1], pixel[2]);
    // delete data
    delete[] pixel;

    return color;
}

void Video::Clear_Screen(void) const
{
    pRenderer->Add(new ClearRequest());
}

void Video::Draw_Rect(const GLRect* rect, float z, const Color* color, RectRequest* request /* = NULL */) const
{
    if (!rect) {
        Draw_Rect(0, 0, static_cast<float>(game_res_w), static_cast<float>(game_res_h), z, color, request);
    }
    else {
        Draw_Rect(rect->m_x, rect->m_y, rect->m_w, rect->m_h, z, color, request);
    }
}

void Video::Draw_Rect(float x, float y, float width, float height, float z, const Color* color, RectRequest* request /* = NULL */) const
{
    if (!color || height == 0 || width == 0) {
        return;
    }

    bool create_request = false;

    if (!request) {
        create_request = true;
        // create request
        request = new RectRequest();
    }

    // rect
    request->m_rect.m_x = x;
    request->m_rect.m_y = y;
    request->m_rect.m_w = width;
    request->m_rect.m_h = height;

    // z position
    request->m_pos_z = z;

    // color
    request->m_color = *color;

    if (create_request) {
        // add request
        pRenderer->Add(request);
    }
}

void Video::Draw_Gradient(const GLRect* rect, float z, const Color* color_1, const Color* color_2, ObjectDirection direction, GradientRequest* request /* = NULL */) const
{
    if (!rect) {
        Draw_Gradient(0, 0, static_cast<float>(game_res_w), static_cast<float>(game_res_h), z, color_1, color_2, direction, request);
    }
    else {
        Draw_Gradient(rect->m_x, rect->m_y, rect->m_w, rect->m_h, z, color_1, color_2, direction, request);
    }
}

void Video::Draw_Gradient(float x, float y, float width, float height, float z, const Color* color_1, const Color* color_2, ObjectDirection direction, GradientRequest* request /* = NULL */) const
{
    if (!color_1 || !color_2 || height == 0 || width == 0) {
        return;
    }

    bool create_request = false;

    if (!request) {
        create_request = true;
        // create request
        request = new GradientRequest();
    }

    // rect
    request->m_rect.m_x = x;
    request->m_rect.m_y = y;
    request->m_rect.m_w = width;
    request->m_rect.m_h = height;

    // z position
    request->m_pos_z = z;

    // color
    request->m_color_1 = *color_1;
    request->m_color_2 = *color_2;

    // direction
    request->m_dir = direction;

    if (create_request) {
        // add request
        pRenderer->Add(request);
    }
}

void Video::Draw_Circle(float x, float y, float radius, float z, const Color* color, CircleRequest* request /* = NULL */) const
{
    if (!color || radius <= 0) {
        return;
    }

    bool create_request = false;

    if (!request) {
        create_request = true;
        // create request
        request = new CircleRequest();
    }

    // position
    request->m_pos.m_x = x;
    request->m_pos.m_y = y;
    // radius
    request->m_radius = radius;

    // z position
    request->m_pos_z = z;

    // color
    request->m_color = *color;

    if (create_request) {
        // add request
        pRenderer->Add(request);
    }
}

void Video::Draw_Line(const GLLine* line, float z, const Color* color, LineRequest* request /* = NULL */) const
{
    if (!line) {
        return;
    }

    Draw_Line(line->m_x1, line->m_y1, line->m_x2, line->m_y2, z, color, request);
}

void Video::Draw_Line(float x1, float y1, float x2, float y2, float z, const Color* color, LineRequest* request /* = NULL */) const
{
    if (!color) {
        return;
    }

    bool create_request = false;

    if (!request) {
        create_request = true;
        // create request
        request = new LineRequest();
    }

    // line
    request->m_line.m_x1 = x1;
    request->m_line.m_y1 = y1;
    request->m_line.m_x2 = x2;
    request->m_line.m_y2 = y2;

    // z position
    request->m_pos_z = z;

    // color
    request->m_color = *color;

    if (create_request) {
        // add request
        pRenderer->Add(request);
    }
}

float Video::Get_Scale(const GLSurface* image, float width, float height, bool only_downscale /* = true */) const
{
    if (!image) {
        return 0;
    }

    // change size
    if (!(only_downscale && image->m_h <= height && image->m_w <= width)) {
        float zoom = width / image->m_w;

        if (height / image->m_h < zoom) { // if height is smaller
            zoom = height / image->m_h;
        }

        return zoom;
    }

    return 1;
}

void Video::Apply_Max_Texture_Size(int& width, int& height) const
{
    const int longest_side = std::max(width, height);
    if (longest_side <= m_max_texture_size)
        return;

    // Apply the same ratio to both sides, keeping even very thin textures valid.
    const auto scaled = [longest_side, this](int side) {
        return std::max(1, static_cast<int>(static_cast<std::int64_t>(side) * m_max_texture_size / longest_side));
    };
    width = scaled(width);
    height = scaled(height);
}

/* Adapted from Jonathan Dummer's image helper functions (MIT license). */
bool Video::Resize_Image(const unsigned char* orig, int width, int height, unsigned char* resampled,
                         int target_width, int target_height) const
{
    if (!orig || !resampled || width <= 0 || height <= 0 || target_width <= 0 || target_height <= 0) {
        return false;
    }

    constexpr std::size_t channels = 4;

    for (int y = 0; y < target_height; ++y) {
        const int first_y = static_cast<std::int64_t>(y) * height / target_height;
        const int end_y = static_cast<std::int64_t>(y + 1) * height / target_height;
        const int block_height = std::max(1, end_y - first_y);
        for (int x = 0; x < target_width; ++x) {
            // Partition the source by the requested output dimensions. When
            // enlarging an axis, repeat the source pixel for an empty interval.
            const int first_x = static_cast<std::int64_t>(x) * width / target_width;
            const int end_x = static_cast<std::int64_t>(x + 1) * width / target_width;
            const int block_width = std::max(1, end_x - first_x);
            const auto area = static_cast<std::uint64_t>(block_width) * block_height;
            std::uint64_t alpha_sum = 0;
            std::uint64_t color_sum[3]{};

            // Accumulate premultiplied samples, then return straight RGBA for OpenGL blending.
            for (int row = 0; row < block_height; ++row) {
                const auto* pixel = orig + (static_cast<std::size_t>(first_y + row) * width + first_x) * channels;
                for (int column = 0; column < block_width; ++column, pixel += channels) {
                    const auto alpha = pixel[3];
                    alpha_sum += alpha;
                    for (int c = 0; c < 3; ++c)
                        color_sum[c] += pixel[c] * alpha;
                }
            }

            auto* output = resampled + (static_cast<std::size_t>(y) * target_width + x) * channels;
            for (int c = 0; c < 3; ++c)
                output[c] = alpha_sum ? (color_sum[c] + alpha_sum / 2) / alpha_sum : 0;
            output[3] = (alpha_sum + area / 2) / area;
        }
    }

    return true;
}

void Video::Save_Screenshot(void)
{
    Render_Finish();

    fs::path filename;

    // The size to read is the size the framebuffer ACTUALLY has, which is what
    // the window reports, not pPreferences->m_video_screen_w/h - the resolution
    // TSC was configured for. The two are the same until the window is resized
    // or the display scales it, and when they differ glReadPixels fills the
    // real framebuffer's worth of pixels into a buffer sized for the configured
    // one and writes past its end. That is what makes the next free() abort
    // with "free(): invalid next size (normal)" instead of the screenshot being
    // merely the wrong size.
    //
    // The other half of the same crash is row padding: GL_PACK_ALIGNMENT
    // defaults to 4, so OpenGL pads every ROW of an RGB image out to a multiple
    // of 4 bytes. At any width whose *3 is not a multiple of 4 - 1366, a common
    // laptop width, gives 4098 - that padding is written past the end of a
    // tightly packed buffer even when the size is right. It is set to 1 below,
    // which is what "tightly packed" means, and restored afterwards so nothing
    // else that reads pixels is affected.
    const sf::Vector2u window_size = mp_window->getSize();
    const unsigned int width = window_size.x;
    const unsigned int height = window_size.y;

    for (unsigned int i = 1; i < 1000; i++) {
        filename = pResource_Manager->Get_User_Screenshot_Directory() / utf8_to_path(int_to_string(i) + ".png");

        if (!File_Exists(filename)) {
            // create image data
            GLubyte* data = new GLubyte[width * height * 3];
            // read opengl screen. GL_PACK_ALIGNMENT decides how OpenGL is
            // allowed to write into `data', and its default of 4 does not
            // match a tightly packed RGB buffer - see the note above the
            // declaration of width.
            GLint old_pack_alignment = 4;
            glGetIntegerv(GL_PACK_ALIGNMENT, &old_pack_alignment);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, static_cast<GLvoid*>(data));
            glPixelStorei(GL_PACK_ALIGNMENT, old_pack_alignment);
            // save
            const bool saved = Save_Surface(filename, data, width, height, 3, true);
            delete[] data;

            if (saved)
                gp_hud->Set_Text(string_format(_("Screenshot %s saved"), int_to_string(i).c_str()));

            // finished
            return;
        }
    }
}

// Keep libpng's longjmp inside a function with no C++ objects to unwind.
// The caller owns the file and both libpng handles, including on failure.
static bool Write_PNG_Rows(FILE* fp, png_structp png_ptr, png_infop info_ptr,
                           const unsigned char* data, unsigned int width, unsigned int height,
                           unsigned int bpp, bool reverse_data)
{
    if (setjmp(png_jmpbuf(png_ptr)))
        return false;

    const int png_color_type = bpp == 4 ? PNG_COLOR_TYPE_RGBA : PNG_COLOR_TYPE_RGB;

    png_init_io(png_ptr, fp);
    png_set_IHDR(png_ptr, info_ptr, width, height, 8, png_color_type,
                 PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_write_info(png_ptr, info_ptr);

    const auto row_bytes = static_cast<std::size_t>(width) * bpp;
    for (unsigned int row = 0; row < height; ++row) {
        // OpenGL screenshots are supplied in bottom-up order.
        const auto source_row = reverse_data ? height - 1 - row : row;
        png_write_row(png_ptr, data + source_row * row_bytes);
    }

    png_write_end(png_ptr, info_ptr);
    return true;
}

bool Video::Save_Surface(const fs::path& filename, const unsigned char* data, unsigned int width, unsigned int height, unsigned int bpp /* = 4 */, bool reverse_data /* = false */) const
{
    if (!data || width == 0 || height == 0 || (bpp != 3 && bpp != 4)) {
        cerr << "Warning: Invalid PNG image data for " << path_to_utf8(filename) << endl;
        return false;
    }

    FILE* fp = NULL;

    // This is bad. libpng directly wants a FILE pointer and there’s no way
    // to use boost’s much better fs::ofstream. So we have to resort to getting
    // the underlying platform-specific representation of `filename' (which is
    // an UTF-16 string on Windows and UTF-8 everywhere else) and then call the
    // platform-specific function to open a unicode-filename file with that platform-
    // specific string. Uah.
#ifdef _WIN32
    fp = _wfopen(filename.native().c_str(), L"wb");
#else
    fp = fopen(filename.native().c_str(), "wb");
#endif

    if (!fp) {
        cerr << "Warning: Video :: Save_Surface : Could not create file " << path_to_utf8(filename) << " for writing" << endl;
        return false;
    }

    png_structp png_ptr = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    png_infop info_ptr = png_ptr ? png_create_info_struct(png_ptr) : nullptr;
    if (!info_ptr) {
        png_destroy_write_struct(&png_ptr, nullptr);
        fclose(fp);
        cerr << "Warning: Could not initialize PNG writer for " << path_to_utf8(filename) << endl;
        return false;
    }

    const bool written = Write_PNG_Rows(fp, png_ptr, info_ptr, data, width, height, bpp, reverse_data);
    png_destroy_write_struct(&png_ptr, &info_ptr);
    if (fclose(fp) != 0 || !written) {
        cerr << "Warning: Could not write PNG " << path_to_utf8(filename) << endl;
        return false;
    }
    return true;
}

static void Handle_Important_Events(Video& video, const sf::Event& event)
{
    // Modal loops and level loading also poll events without running the usual input handlers.
    if (const auto* resized = event.getIf<sf::Event::Resized>()) {
        video.Window_Resized(resized->size);
    }
    else if (event.is<sf::Event::JoystickConnected>() || event.is<sf::Event::JoystickDisconnected>()) {
        pJoystick->Init();
    }
}

void Video::Set_Window_Title(const std::string& title)
{
    mp_window->setTitle(sf::String::fromUtf8(title.begin(), title.end()));
}

std::optional<sf::Event> Video::PollEvent() {
    std::optional<sf::Event> opt_event = mp_window->pollEvent();
    if (opt_event) {
        Handle_Important_Events(*this, *opt_event);
    }
    return opt_event;
}

std::optional<sf::Event> Video::WaitEvent() {
    std::optional<sf::Event> opt_event = mp_window->waitEvent();
    if (opt_event) {
        Handle_Important_Events(*this, *opt_event);
    }
    return opt_event;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

void Draw_Effect_Out(EffectFadeOut effect /* = EFFECT_OUT_RANDOM */, float speed /* = 1 */)
{
    if (effect == EFFECT_OUT_RANDOM) {
        effect = static_cast<EffectFadeOut>(Presentation_Random(EFFECT_OUT_AMOUNT - 1) + 1);
    }

    switch (effect) {
    case EFFECT_OUT_BLACK: {
        Color color = static_cast<uint8_t>(0);

        for (float i = 1; i > 0; i -= (speed / 30) * pFramerate->m_speed_factor) {
            color.alpha = static_cast<uint8_t>(45 - (45 * i));

            // create request
            RectRequest* request = new RectRequest();
            pVideo->Draw_Rect(NULL, 0.9f, &color, request);

            request->m_render_count = 2;

            // add request
            pRenderer->Add(request);

            pVideo->Render();

            pFramerate->Update();
            // maximum fps
            Correct_Frame_Time(100);
        }

        break;
    }
    case EFFECT_OUT_HORIZONTAL_VERTICAL: {
        const int hor = static_cast<int>(Presentation_Random(2)) - 1;
        float pos = 0;
        float pos_end = 0;

        // horizontal
        if (hor) {
            pos = static_cast<float>(game_res_w);
        }
        // vertical
        else {
            pos = static_cast<float>(game_res_h);
        }

        Color color = Color(static_cast<uint8_t>(0), 0, 0, 0);
        float alpha = 10.0f;

        while (pos > pos_end * 0.5f) {
            // fade alpha in
            if (alpha < 255.0f) {
                alpha += 10 * pFramerate->m_speed_factor;

                if (alpha > 255.0f) {
                    alpha = 255.0f;
                }

                color.alpha = static_cast<uint8_t>(alpha);
            }

            // draw gradient
            GradientRequest* gradient_request = new GradientRequest();

            // horizontal
            if (hor) {
                pos -= 20 * pFramerate->m_speed_factor;
                pos_end = static_cast<float>(game_res_w) - pos;
                // left
                pVideo->Draw_Gradient(0, 0, pos_end, static_cast<float>(game_res_h), 0.9f, &color, &black, DIR_HORIZONTAL, gradient_request);
            }
            // vertical
            else {
                pos -= 15 * pFramerate->m_speed_factor;
                pos_end = static_cast<float>(game_res_h) - pos;
                // top
                pVideo->Draw_Gradient(0, 0, static_cast<float>(game_res_w), pos_end, 0.9f, &color, &black, DIR_VERTICAL, gradient_request);
            }

            gradient_request->m_render_count = 2;
            // add request
            pRenderer->Add(gradient_request);

            gradient_request = new GradientRequest();

            // horizontal
            if (hor) {
                // right
                pVideo->Draw_Gradient(static_cast<float>(game_res_w) - pos_end, 0, pos_end, static_cast<float>(game_res_h), 0.9f, &color, &black, DIR_HORIZONTAL, gradient_request);
            }
            // vertical
            else {
                // down
                pVideo->Draw_Gradient(0, static_cast<float>(game_res_h) - pos_end, static_cast<float>(game_res_w), pos_end, 0.9f, &color, &black, DIR_VERTICAL, gradient_request);
            }

            gradient_request->m_render_count = 2;
            // add request
            pRenderer->Add(gradient_request);

            // draw game
            Draw_Game();

            pVideo->Render();

            pFramerate->Update();
            // maximum fps
            Correct_Frame_Time(100);
        }
        break;
    }
    case EFFECT_OUT_BIG_ITEM: {
        float f = 0.1f;
        GLSurface* image = NULL;

        // item based on the camera x position
        if (pActive_Camera->m_x < 2000) {
            image = pVideo->Get_Surface("game/items/berry_big.png");
        }
        else if (pActive_Camera->m_x < 5000) {
            image = pVideo->Get_Surface("game/items/fireberry_1.png");
        }
        else if (pActive_Camera->m_x < 10000) {
            image = pVideo->Get_Surface("game/items/berry_life.png");
        }
        else if (pActive_Camera->m_x < 20000) {
            image = pVideo->Get_Surface("game/items/lemon_1.png");
        }
        else {
            image = pVideo->Get_Surface("game/items/cookie.png");
        }

        Color color = white;

        while (f < 50) {
            Draw_Game();

            f += 0.9f * pFramerate->m_speed_factor * speed * (f / 7);

            color = Color(static_cast<uint8_t>(255 - (f * 4)), 255 - static_cast<uint8_t>(f * 4), 255 - static_cast<uint8_t>(f * 4), 200 - static_cast<uint8_t>(f * 4));

            // ## item
            // create request
            SurfaceRequest* request = new SurfaceRequest();
            image->Blit((game_res_w * 0.5f) - ((image->m_w * f) / 2) , game_res_h * 0.5f - ((image->m_h * f) / 2), 0.9f, request);

            request->m_blend_sfactor = GL_SRC_ALPHA;
            request->m_blend_dfactor = GL_ONE;

            request->m_color = color;

            // scale
            request->m_scale_x = f;
            request->m_scale_y = f;

            // add request
            pRenderer->Add(request);


            // ## additional black fadeout
            color = Color(0, 0, 0, static_cast<uint8_t>(50 + (f * 4)));

            // create request
            RectRequest* rect_request = new RectRequest();
            pVideo->Draw_Rect(NULL, 0.901f, &color, rect_request);

            // add request
            pRenderer->Add(rect_request);

            pVideo->Render();
            pFramerate->Update();
        }

        break;
    }
    case EFFECT_OUT_RANDOM_COLOR_BOOST: {
        unsigned int rand_color_num = Presentation_Random(4);

        Color rand_color;

        // red
        if (rand_color_num == 0) {
            rand_color = Color(static_cast<uint8_t>(1), 20, 20, 4);
        }
        // green
        else if (rand_color_num == 1) {
            rand_color = Color(static_cast<uint8_t>(20), 1, 20, 4);
        }
        // blue
        else if (rand_color_num == 2) {
            rand_color = Color(static_cast<uint8_t>(20), 20, 1, 4);
        }
        // yellow
        else {
            rand_color = Color(static_cast<uint8_t>(1), 1, 40, 4);
        }

        // rect size
        float rect_size = 1.0f;

        while (rect_size < 200.0f) {
            rect_size += 4.0f * pFramerate->m_speed_factor;

            for (unsigned int g = 0; g < 50; g++) {
                // create request
                RectRequest* request = new RectRequest();
                pVideo->Draw_Rect(Presentation_Random_Float(-rect_size * 0.5f, game_res_w - rect_size * 0.5f), Presentation_Random_Float(-rect_size * 0.5f, game_res_h - rect_size * 0.5f), rect_size, rect_size, 0.9f, &rand_color, request);

                request->m_render_count = 2;

                request->m_blend_sfactor = GL_SRC_ALPHA;
                request->m_blend_dfactor = GL_ONE_MINUS_SRC_COLOR;

                // add request
                pRenderer->Add(request);
            }

            pVideo->Render();
            pFramerate->Update();
        }
        break;
    }
    case EFFECT_OUT_BLACK_TILED_RECTS: {
        // grid settings
        const unsigned int tiles_num_hor = 8;
        const unsigned int tiles_num_ver = 6;
        const unsigned int tiles_num = tiles_num_hor * tiles_num_ver;

        // the grid
        float grid[tiles_num_ver][tiles_num_hor];

        // init grid
        for (unsigned int i = 0; i < tiles_num_ver; i++) {
            for (unsigned int j = 0; j < tiles_num_hor; j++) {
                grid[i][j] = 0.0f;
            }
        }

        unsigned int selected_tile_x = 0;
        unsigned int selected_tile_y = 0;

        unsigned int activated_tiles = 0;

        GLRect dest(0, 0, static_cast<float>(game_res_w) / tiles_num_hor, static_cast<float>(game_res_h) / tiles_num_ver);
        Color color = black;

        // update until the latest tile did fade in
        while (grid[selected_tile_y][selected_tile_x] < 60.0f) {
            // if not all activated
            if (activated_tiles < tiles_num) {
                // find an unused rect
                while (grid[selected_tile_y][selected_tile_x] > 0.1f) {
                    unsigned int temp = Presentation_Random(tiles_num);

                    selected_tile_y = temp / tiles_num_hor;
                    selected_tile_x = temp % tiles_num_hor;
                }

                // activate it
                grid[selected_tile_y][selected_tile_x] = 0.2f;
                activated_tiles++;
            }

            // fade in and draw all activated tiles
            for (unsigned int x = 0; x < tiles_num_hor; x++) {
                for (unsigned int y = 0; y < tiles_num_ver; y++) {
                    // not activated
                    if (grid[y][x] < 0.1f) {
                        continue;
                    }

                    // fade in
                    if (grid[y][x] < 120.0f) {
                        grid[y][x] += pFramerate->m_speed_factor;

                        if (grid[y][x] > 120.0f) {
                            grid[y][x] = 120.0f;
                        }
                    }

                    // set position
                    dest.m_x = x * dest.m_w;
                    dest.m_y = y * dest.m_h;
                    // set alpha
                    color.alpha = static_cast<uint8_t>(grid[y][x] * 0.4f);

                    // create request
                    RectRequest* request = new RectRequest();
                    pVideo->Draw_Rect(&dest, 0.9f, &color, request);

                    // rotation
                    request->m_rot_z = grid[y][x] * 5.0f;

                    // scale
                    request->m_scale_x = 0.1f + (grid[y][x] * 0.02f);
                    request->m_scale_y = request->m_scale_x;
                    request->m_rect.m_x -= (dest.m_w * 0.5f) * (request->m_scale_x - 1.0f);
                    request->m_rect.m_y -= (dest.m_h * 0.5f) * (request->m_scale_y - 1.0f);


                    request->m_render_count = 2;
                    // add request
                    pRenderer->Add(request);
                }
            }

            pVideo->Render();
            pFramerate->Update();
            // correction needed
            Correct_Frame_Time(speedfactor_fps * 2);
        }
        break;
    }
    case EFFECT_OUT_FIXED_COLORBOX: {
        Color start_color;

        const unsigned int rand_color = Presentation_Random(2);

        // green
        if (rand_color == 0) {
            start_color = Color(static_cast<uint8_t>(10), 55, 10, 250);
        }
        // blue
        else {
            start_color = Color(static_cast<uint8_t>(10), 10, 55, 250);
        }

        Color color = start_color;
        float color_mod = 1.0f;

        // position
        float pos_x = 0;
        float pos_y = 0;
        // size
        float rect_size = 20;
        // rect used for grid drawing
        GLRect rect;

        // animate until size reached the limit
        while (rect_size < 35) {
            // add size
            rect_size += 0.3f * pFramerate->m_speed_factor;

            // change color modification
            if (color_mod > 0.0f) {
                color_mod -= 0.04f * pFramerate->m_speed_factor;

                if (color_mod < 0.0f) {
                    color_mod = 0.0f;
                }

                // darken color
                color.red = static_cast<uint8_t>(start_color.red * color_mod);
                color.green = static_cast<uint8_t>(start_color.green * color_mod);
                color.blue = static_cast<uint8_t>(start_color.blue * color_mod);
                color.alpha = static_cast<uint8_t>(rect_size * 0.3f);
            }

            // continuous random position advance
            float random = Presentation_Random_Float(2.0f, 3.0f);
            pos_x -= random;
            pos_y -= random + Presentation_Random_Float(0.1f, 0.1f);

            // draw rects as a net
            // horizontal
            for (rect.m_x = pos_x; rect.m_x < game_res_w; rect.m_x += 20 + (rect_size * color_mod)) {
                // vertical
                for (rect.m_y = pos_y; rect.m_y < game_res_h; rect.m_y += 20 + (rect_size * color_mod)) {
                    rect.m_w = Presentation_Random_Float(1.0f, 0.2f + (rect_size * 1.5f));
                    rect.m_h = Presentation_Random_Float(1.0f, 0.2f + (rect_size * 1.5f));

                    // create request
                    RectRequest* request = new RectRequest();
                    pVideo->Draw_Rect(&rect, 0.9f, &color, request);

                    request->m_render_count = 2;

                    // add request
                    pRenderer->Add(request);
                }
            }

            Color rect_color;
            rect_color.red = static_cast<uint8_t>(start_color.red * 0.1f * color_mod);
            rect_color.green = static_cast<uint8_t>(start_color.green * 0.1f * color_mod);
            rect_color.blue = static_cast<uint8_t>(start_color.blue * 0.1f * color_mod);
            rect_color.alpha = static_cast<uint8_t>(rect_size * 3);
            // create request
            RectRequest* request = new RectRequest();
            pVideo->Draw_Rect(NULL, 0.9f, &rect_color, request);

            request->m_render_count = 2;

            request->m_blend_sfactor = GL_SRC_ALPHA;
            request->m_blend_dfactor = GL_ONE_MINUS_SRC_COLOR;

            // add request
            pRenderer->Add(request);

            pVideo->Render();
            pFramerate->Update();
            // correction needed
            Correct_Frame_Time(speedfactor_fps * 2);
        }
        break;
    }
    default:
        break;  // be happy
    }

    pFramerate->Update();
}

void Draw_Effect_In(EffectFadeIn effect /* = EFFECT_IN_RANDOM */, float speed /* = 1 */)
{
    // Clear render cache
    pRenderer->Clear(true);

    if (effect == EFFECT_IN_RANDOM) {
        effect = static_cast<EffectFadeIn>(Presentation_Random(EFFECT_IN_AMOUNT - 1) + 1);
    }

    switch (effect) {
    case EFFECT_IN_BLACK: {
        Color color = static_cast<uint8_t>(0);

        for (float i = 1; i > 0; i -= (speed / 30) * pFramerate->m_speed_factor) {
            color.alpha = static_cast<uint8_t>(255 * i);

            // create request
            RectRequest* request = new RectRequest();
            pVideo->Draw_Rect(NULL, 0.9f, &color, request);

            // add request
            pRenderer->Add(request);

            Draw_Game();

            pVideo->Render();

            pFramerate->Update();
            // maximum fps
            Correct_Frame_Time(100);
        }

        break;
    }
    default:
        break;  // be happy
    }

    pFramerate->Update();
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

Video* pVideo = NULL;

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
