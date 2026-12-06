#ifndef TSC_WORLD_EDITOR_HPP
#define TSC_WORLD_EDITOR_HPP
#include "../core/editor/editor.hpp"

namespace TSC {
    class EditorWorld: public Editor
    {
    public:
        EditorWorld();
        virtual ~EditorWorld();

        virtual void Enable(SpriteManager* p_sprite_manager);
        virtual void Disable(void);
        void Set_World(Overworld* p_world);

        virtual std::string Status_Bar_Ident() const;

        // Menu functions
        virtual bool Function_New(void);
        virtual void Function_Load(void);
        virtual void Function_Save(bool with_dialog = false);
        //virtual void Function_Save_as( void );
        //void Function_Settings( void );

        virtual vector<Sprite*> Parse_Items_File();

        // This one should be private...
        Overworld* mp_overworld;
    private:
        static std::vector<Sprite*> items_loader_callback(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager, void* p_data);
    };

    extern EditorWorld* pWorld_Editor;
}
#endif
