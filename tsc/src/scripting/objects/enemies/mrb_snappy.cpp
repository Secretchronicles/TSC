#include "../mrb_uids.hpp"
#include "mrb_snappy.hpp"

#include "../../../core/game_core.hpp"
#include "../../../core/sprite_manager.hpp"
#include "../../../core/xml_attributes.hpp"
#include "../../../enemies/snappy.hpp"
#include "../../../level/level.hpp"

namespace TSC {

mrb_value Snappy::Create_MRuby_Object(mrb_state* state)
{
    return mrb_obj_value(Data_Wrap_Struct(state, mrb_class_get(state, "Snappy"), &Scripting::rtTSC_Scriptable, this));
}

namespace Scripting {

/**
 * Class: Snappy
 * Parent: L<Enemy>
 *
 * A fish that patrols inside a water volume. Use C<Snappy.new(x, y)> to
 * place one by script and C<in_water?> to check whether it is swimming.
 */
/**
 * Method: Snappy::new
 *
 *   new(x, y) → a_snappy
 *
 * Create a fish at the supplied world coordinates.
 */

/**
 * Method: Snappy#in_water?
 *
 *   in_water?() → true or false
 *
 * Return whether the fish is inside a water volume.
 */
void Init_Snappy(mrb_state* state)
{
    auto* klass = mrb_define_class(state, "Snappy", mrb_class_get(state, "Enemy"));
    MRB_SET_INSTANCE_TT(klass, MRB_TT_DATA);
    mrb_define_method(state, klass, "initialize", [](mrb_state* state, mrb_value self) {
        mrb_float x, y;
        mrb_get_args(state, "ff", &x, &y);
        XmlAttributes attrs;
        attrs["posx"] = float_to_string(static_cast<float>(x));
        attrs["posy"] = float_to_string(static_cast<float>(y));
        auto* sprites = Get_Script_Sprite_Manager(state);
        auto* fish = new Snappy(attrs, sprites);
        DATA_PTR(self) = fish;
        DATA_TYPE(self) = &rtTSC_Scriptable;
        fish->Set_Spawned(true);
        Add_Script_Sprite(state, self, fish);
        return self;
    }, MRB_ARGS_REQ(2));
    mrb_define_method(state, klass, "in_water?", [](mrb_state* state, mrb_value self) {
        return mrb_bool_value(Get_Data_Ptr<Snappy>(state, self)->In_Water());
    }, MRB_ARGS_NONE());
}

} // namespace Scripting
} // namespace TSC
