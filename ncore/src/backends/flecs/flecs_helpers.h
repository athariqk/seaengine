#pragma once

#include <vector>

#include <flecs.h>

#include <ncore/runtime/ecs/ecs_system.h>

namespace nc {
class EcsWorld;
}

namespace nc::detail {

struct FlecsQueryBuilder {
    EcsEntity assoc_entity = 0; // 0 = invalid
    EcsWorld& world;
    String name;
    String expr;
    DynamicArray<ecs_term_t> terms;
    bool built = false;

    FlecsQueryBuilder( EcsWorld& w NC_LIFETIME_BOUND, String n ) : world( w ), name( std::move( n ) ) {}
    FlecsQueryBuilder( EcsEntity e, EcsWorld& w NC_LIFETIME_BOUND, String n ) : assoc_entity( e ), world( w ), name( n )
    {}

    // Wraps our data into Flecs' C struct
    // TODO: use implicit conversion opr overloading
    ecs_query_desc_t get_as_descriptor() const
    {
        ecs_query_desc_t desc{};
        desc.entity     = assoc_entity;
        desc.cache_kind = EcsQueryCacheDefault;
        memcpy( desc.terms, terms.data(), terms.size() * sizeof( ecs_term_t ) );
        if (!expr.empty()) {
            desc.expr = expr.c_str();
        }
        return desc;
    }
};

inline ecs_entity_t map_phase( EcsSystemPhase p )
{
    switch (p) {
        case EcsSystemPhase::INIT:
            return EcsOnStart;
        case EcsSystemPhase::PRE_FRAME:
            return EcsPreFrame;
        case EcsSystemPhase::PRE_UPDATE:
            return EcsPreUpdate;
        case EcsSystemPhase::UPDATE:
            return EcsOnUpdate;
        case EcsSystemPhase::POST_UPDATE:
            return EcsPostUpdate;
        case EcsSystemPhase::FIXED_UPDATE:
            return EcsOnUpdate; // TODO: custom pipeline
        case EcsSystemPhase::POST_FRAME:
            return EcsPostFrame;
        default:
            NC_ASSERT_MSG( false, "Unknown system phase" );
            return 0;
    }
}

} // namespace nc::detail
