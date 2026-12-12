#if PROTOCOL_VERSION > 777 /* > 26.3 */
#include "botcraft/Game/Entities/entities/monster/zombie/FrostbiteEntity.hpp"

namespace Botcraft
{
    FrostbiteEntity::FrostbiteEntity()
    {
        // Initialize all attributes with default values
        attributes.insert({ EntityAttribute::Type::MaxHealth, EntityAttribute(EntityAttribute::Type::MaxHealth, 24.0) });
        attributes.insert({ EntityAttribute::Type::MovementSpeed, EntityAttribute(EntityAttribute::Type::MovementSpeed, 0.21) });
    }

    FrostbiteEntity::~FrostbiteEntity()
    {

    }


    std::string FrostbiteEntity::GetName() const
    {
        return "frostbite";
    }

    EntityType FrostbiteEntity::GetType() const
    {
        return EntityType::Frostbite;
    }


    std::string FrostbiteEntity::GetClassName()
    {
        return "frostbite";
    }

    EntityType FrostbiteEntity::GetClassType()
    {
        return EntityType::Frostbite;
    }


    double FrostbiteEntity::GetWidthImpl() const
    {
        return 0.6;
    }

    double FrostbiteEntity::GetHeightImpl() const
    {
        return 1.95;
    }

}
#endif
