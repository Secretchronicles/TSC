#ifndef TSC_LEVEL_EDITOR_HPP
#define TSC_LEVEL_EDITOR_HPP
#include "../core/editor/editor.hpp"
#include <chrono>
#include <optional>

namespace TSC {
    class EditorLevel: public Editor
    {
    public:
        EditorLevel();
        virtual ~EditorLevel();

        virtual void Enable(SpriteManager* p_sprite_manager);
        virtual void Disable(void);
        void Set_Level(Level* p_level);
        void Update() override;

        virtual std::string Status_Bar_Ident() const;

        virtual bool Key_Down(const sf::Event& evt);

        // Menu functions
        virtual bool Function_New(void);
        virtual void Function_Load(void);
        virtual void Function_Save(bool with_dialog = false);
        virtual void Function_Save_as(void);
        virtual void Function_Delete(void);
        virtual void Function_Settings(void);

        virtual vector<Sprite*> Parse_Items_File();

        LevelSettings m_settings_screen;

    private:
        static std::vector<Sprite*> items_loader_callback(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager, void* p_data);
        void load_background_images_into_cegui();
        bool cycle_object_massive_type(Sprite* obj) const;
        boost::filesystem::path Get_Backup_Path(const boost::filesystem::path& filename) const;
        void Remove_Backup(const boost::filesystem::path& filename);
        bool Offer_Backup_Recovery();
        void Update_Backup();

        Level* mp_level;
        std::optional<std::string> m_backup_checkpoint;
        std::chrono::steady_clock::time_point m_last_backup;
        bool m_offer_backup = true;
        bool m_defer_backup = false;
        size_t m_focused_exit;
    };

    extern EditorLevel* pLevel_Editor;
}

#endif
