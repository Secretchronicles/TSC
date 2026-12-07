#ifndef TSC_LEVEL_OBJECT_FACTORY_HPP
#define TSC_LEVEL_OBJECT_FACTORY_HPP

#include <vector>

namespace TSC {

class Sprite;
class SpriteManager;
class XmlAttributes;

using Level_Object_Factory = std::vector<Sprite*> (*)(XmlAttributes&, int, SpriteManager*);

// Register in the implementation file of the class that handles the XML element.
bool Register_Level_Object(const char* tag, const char* type, Level_Object_Factory create);

template<class Object>
bool Register_Level_Object(const char* tag, const char* type = "")
{
    return Register_Level_Object(tag, type,
        [](XmlAttributes& attributes, int, SpriteManager* manager) -> std::vector<Sprite*> {
            return {new Object(attributes, manager)};
        });
}

} // namespace TSC

#endif
