#if PROTOCOL_VERSION > 777 /* > 26.3 */
#include "botcraft/Game/Entities/entities/projectile/throwableitemprojectile/IceBallEntity.hpp"

namespace Botcraft
{
    IceBallEntity::IceBallEntity()
    {

    }

    IceBallEntity::~IceBallEntity()
    {

    }


    std::string IceBallEntity::GetName() const
    {
        return "ice_ball";
    }

    EntityType IceBallEntity::GetType() const
    {
        return EntityType::IceBall;
    }


    std::string IceBallEntity::GetClassName()
    {
        return "ice_ball";
    }

    EntityType IceBallEntity::GetClassType()
    {
        return EntityType::IceBall;
    }


    double IceBallEntity::GetWidthImpl() const
    {
        return 0.25;
    }

    double IceBallEntity::GetHeightImpl() const
    {
        return 0.25;
    }

}
#endif
