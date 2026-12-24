/***************************************************************************
 * video.h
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

#ifndef TSC_VIDEO_HPP
#define TSC_VIDEO_HPP

#include "../core/global_basic.hpp"
#include "../core/global_game.hpp"
#include "../video/color.hpp"
#include <memory>

namespace TSC {

    /* *** *** *** *** *** *** *** Effect types *** *** *** *** *** *** *** *** *** *** */

    enum EffectFadeOut {
        EFFECT_OUT_RANDOM,
        // fade out the screen to black
        EFFECT_OUT_BLACK,
        // black color gradient rectangles moving to the middle from left/right or up/down
        EFFECT_OUT_HORIZONTAL_VERTICAL,
        // an item slowly moves into the screen
        EFFECT_OUT_BIG_ITEM,
        // changes the screen to a random color while fading out
        EFFECT_OUT_RANDOM_COLOR_BOOST,
        // big black rotating rectangles pop up somewhat randomly on a tiled grid
        EFFECT_OUT_BLACK_TILED_RECTS,
        // small fast random alpha color boxes fades out the screen
        EFFECT_OUT_FIXED_COLORBOX,
        EFFECT_OUT_AMOUNT
    };

    enum EffectFadeIn {
        EFFECT_IN_RANDOM,
        EFFECT_IN_BLACK, // fade in the screen from black
        EFFECT_IN_AMOUNT
    };

    /* *** *** *** *** *** *** *** Video class *** *** *** *** *** *** *** *** *** *** */

    class Video {
    public:
        void Render_Split_View(bool right);
        Video(void);
        ~Video(void);

        /* Initialize the screen surface
         * reload_textures_from_file: if set reloads all textures from the original file
         * use_preferences: if set use user preferences settings
         * shows an error if failed and exits
         * Calls several subinitialisations.
        */
        void Init_Video(bool reload_textures_from_file = false, bool use_preferences = true);

        /* Initialize the image cache and recreates cache if game version changed
         * recreate : if set force cache recreation
         * Sets the CEGUI root window to the loading screen. If you own a CEGUI
         * root window, destroy it before calling this function.
        */
        void Init_Image_Cache(bool recreate = false);

        /* Test if the given resolution and bits per pixel are valid
         * if flags aren't set they are auto set from the preferences
         * returns 0 if the requested mode is not supported under any bit depth,
         * or returns the bits-per-pixel of the closest available mode
        */
        int Test_Video(int width, int height, int bpp, int flags = 0) const;

        /* Get the supported resolutions for the current screen pixel format
         * if flags aren't set they are set to the default
        */
        vector<SizeInt> Get_Supported_Resolutions(int flags = 0) const;

        // make the opengl context active for the current thread
        void Make_GL_Context_Current(void);
        // make the opengl context inactive for the current thread
        void Make_GL_Context_Inactive(void);

        // Render. Should be called from a thread
        void Render_From_Thread(void);
        // Render game, GUI and swap the opengl buffer
        void Render(bool threaded = false);
        // Finish thread rendering
        void Render_Finish(void);

        // Convert window pixels to the game's virtual resolution.
        sf::Vector2f Window_To_Game(sf::Vector2f position) const;
        float Window_To_Game_Width(float width) const;

        // Toggle fullscreen video mode ( new mode is set to preferences )
        void Toggle_Fullscreen(void);

        /* Check if the image was already loaded and returns a pointer to it else it will be loaded
         * The returned image should not be deleted or modified.
         */
        GLSurface* Get_Surface(boost::filesystem::path filename, bool print_errors = true);

        // Software image
        class SoftwareImage {
        public:
            SoftwareImage(void)
            {
                m_sf_image = NULL;
                m_settings = NULL;
            };

            sf::Image* m_sf_image;
            ImageSettingsData* m_settings;
            bool m_used_fallback = false; /// The sprite's own PNG replaced an unreadable base.
            bool m_from_cache = false;
            boost::filesystem::path m_cache_png_path; /// The cache path for the sprite’s resolved PNG name.
            boost::filesystem::path m_real_png_path; /// The fully resolved path to the loaded PNG image file.
        };

        /* Load and return the software image with the settings data
         * The returned image should be deleted if not used anymore but not the settings data which is managed
         * load_settings : enable file settings if set to 1
         * print_errors : print errors if image couldn't be created or loaded
        */
        SoftwareImage Load_Image(boost::filesystem::path filename, bool load_settings = true, bool print_errors = true) const;

        /* Load and return the hardware image
         * use_settings : enable file settings if set to 1
         * print_errors : print errors if image couldn't be created or loaded
         * The returned image should be deleted if not used anymore
        */
        GLSurface* Load_GL_Surface(boost::filesystem::path filename, bool use_settings = true, bool print_errors = true);

        /* Convert to a scaled software image with a power of 2 size and 32 bits per pixel.
         * Conversion only happens if needed.
         * surface : the source image which gets converted if needed
         * Do not use p_sf_image after calling this function anymore,
         * use the result instead (nullptr on copy failure).
         * This function takes ownership of p_sf_image.
        */
        sf::Image* Convert_To_Final_Software_Image(sf::Image* p_sf_image) const;

        /* Convert an SFML image to a GL image
         * surface : the source SFML image which will be auto-deleted.
         * mipmap : create texture mipmaps
         * force_width/height : force the given width and height
        */
        GLSurface* Create_Texture(sf::Image* p_sf_image, bool mipmap = false, unsigned int force_width = 0, unsigned int force_height = 0, const boost::filesystem::path& cache_path = {}, bool from_cache = false) const;

        /* Copy pixels to the bound GL texture
         * mipmap : create texture mipmaps
        */
        void Create_GL_Texture(unsigned int width, unsigned int height, const void* pixels, bool mipmap = false) const;

        // Get pixel color of the given position on the screen
        Color Get_Pixel(int x, int y) const;

        // Reset and clear the screen
        void Clear_Screen(void) const;
        /* Draw a rectangle
         * if request is NULL automatically creates the request
        */
        void Draw_Rect(const GLRect* rect, float z, const Color* color, RectRequest* request = NULL) const;
        void Draw_Rect(float x, float y, float width, float height, float z, const Color* color, RectRequest* request = NULL) const;
        /* Draw a gradient
         * if request is NULL automatically creates the request
        */
        void Draw_Gradient(const GLRect* rect, float z, const Color* color_1, const Color* color_2, ObjectDirection direction, GradientRequest* request = NULL) const;
        void Draw_Gradient(float x, float y, float width, float height, float z, const Color* color_1, const Color* color_2, ObjectDirection direction, GradientRequest* request = NULL) const;
        // Draw a circle
        //void Draw_Circle( GL_circle *circle, float z, Color *color, cCircleRequest *request = NULL );
        void Draw_Circle(float x, float y, float radius, float z, const Color* color, CircleRequest* request = NULL) const;
        // Draw a line
        void Draw_Line(const GLLine* line, float z, const Color* color, LineRequest* request = NULL) const;
        void Draw_Line(float x1, float y1, float x2, float y2, float z, const Color* color, LineRequest* request = NULL) const;

        /* Return the scale size if the image is bigger as the given size
         * also upscales if only_downscale is set to 0
        */
        float Get_Scale(const GLSurface* image, float width, float height, bool only_downscale = true) const;
        // scale the size down if the width or height is bigger than the maximum supported texture size
        void Apply_Max_Texture_Size(int& width, int& height) const;

        // Resize straight RGBA pixels into a buffer sized for the requested dimensions.
        bool Resize_Image(const unsigned char* orig, int width, int height, unsigned char* resampled,
                          int target_width, int target_height) const;

        // Save an image of the current screen
        void Save_Screenshot(void);
        // Save data as png image
        void Save_Surface(const boost::filesystem::path& filename, const unsigned char* data, unsigned int width, unsigned int height, unsigned int bpp = 4, bool reverse_data = false) const;

        void Set_Window_Title(const std::string& title);
        void Window_Resized(sf::Vector2u size);
        // Keep window size and joystick state current when an event is retrieved.
        std::optional<sf::Event> PollEvent();
        // Apply the same updates when waiting for input.
        std::optional<sf::Event> WaitEvent();

        // available OpenGL version
        float m_opengl_version;

        // using double buffering
        bool m_double_buffer;

        // screen red, green and blue color bit size
        int m_rgb_size[3];

        // default drawing buffer
        GLint m_default_buffer;
        // max texture size
        GLint m_max_texture_size;

        // if audio initialization failed
        bool m_audio_init_failed;
        // if joystick initialization failed
        bool m_joy_init_failed;

        // active image cache directory
        boost::filesystem::path m_imgcache_dir;

        // geometry quality level 0.0 - 1.0
        float m_geometry_quality;
        // texture quality level 0.0 - 1.0
        float m_texture_quality;

        sf::RenderWindow* mp_window;

#if defined(__unix__) && !defined(__APPLE__)
        // current opengl context
        GLXContext glx_context;
#endif
        // rendering thread
        boost::thread m_render_thread;

        // GUI System
        std::unique_ptr<CEGUI::Logger> mp_cegui_logger;
        CEGUI::OpenGLRenderer* mp_cegui_renderer;
        CEGUI::XMLParser* mp_cegui_xmlparser;
        CEGUI::ImageCodec* mp_cegui_imgcodec;

        CEGUI::Tooltip* mp_default_tooltip;

        //private: // FIXME: Make these private:
        // Initialize OpenGL with current settings
        void Init_OpenGL(void);
        // Initialize the CEGUI System and Renderer
        void Init_CEGUI(void);
        // Initialize Geometry with current settings
        void Init_Geometry(void);
        // Initialize Texture detail settings
        void Init_Texture_Detail(void);

        // if set video is initialized successfully
        bool m_initialised;

    private:
        void Update_Render_Size(sf::Vector2u size);
        boost::filesystem::path Image_Cache_Path(const boost::filesystem::path& filename,
                                                const boost::filesystem::path& cache_dir) const;
        sf::Vector2f m_window_to_game_scale{1.0f, 1.0f};
    };

    /* Draw an Screen Fadeout Effect
     * if effect is RANDOM_EFFECT a random effect is selected
    */
    void Draw_Effect_Out(EffectFadeOut effect = EFFECT_OUT_RANDOM, float speed = 1);

    /* Draw an Screen Fadein Effect
     * if effect is RANDOM_EFFECT a random effect is selected
    */
    void Draw_Effect_In(EffectFadeIn effect = EFFECT_IN_RANDOM, float speed = 1);

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

// Video Handler
    extern Video* pVideo;

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
