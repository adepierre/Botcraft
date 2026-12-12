#pragma once

#if PROTOCOL_VERSION < 778 /* < 26.4 */
#include "botcraft/Game/Entities/entities/projectile/throwableitemprojectile/ThrowableItemProjectileEntity.hpp"
#else
#include "botcraft/Game/Entities/entities/projectile/throwableitemprojectile/ThrowableBallProjectileEntity.hpp"
#endif

namespace Botcraft
{
#if PROTOCOL_VERSION < 778 /* < 26.4 */
    class SnowballEntity : public ThrowableItemProjectileEntity
#else
    class SnowballEntity : public ThrowableBallProjectileEntity
#endif
    {
    protected:
        static constexpr int metadata_count = 0;
#if PROTOCOL_VERSION < 778 /* < 26.4 */
        static constexpr int hierarchy_metadata_count = ThrowableItemProjectileEntity::metadata_count + ThrowableItemProjectileEntity::hierarchy_metadata_count;
#else
        static constexpr int hierarchy_metadata_count = ThrowableBallProjectileEntity::metadata_count + ThrowableBallProjectileEntity::hierarchy_metadata_count;
#endif

    public:
        SnowballEntity();
        virtual ~SnowballEntity();

        // Object related stuff
        virtual std::string GetName() const override;
        virtual EntityType GetType() const override;

        // Static stuff, for easier comparison
        static std::string GetClassName();
        static EntityType GetClassType();

    protected:
        virtual double GetWidthImpl() const override;
        virtual double GetHeightImpl() const override;

    };
}
