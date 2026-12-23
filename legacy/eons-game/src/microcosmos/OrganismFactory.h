#pragma once

#include <ncore/foundation/random.h>
#include <ncore/runtime/ecs/ecs_world.h>
#include <ncore/services/servicedb.h>
#include <ncore/services/video/render_service.h>

#include <microcosmos/SpeciesRegistry.h>
#include <microcosmos/components/OrganismAIComponent.h>
#include <microcosmos/components/OrganismComponent.h>
#include <microcosmos/components/SpeciesComponent.h>

namespace OrganismFactory {

inline OrganismComponent create(
    [[maybe_unused]] nc::EcsWorld& world, [[maybe_unused]] SpeciesRegistry& reg,
    [[maybe_unused]] SpeciesComponent* species
)
{
    auto instance = world.entity();

    float spawn_x = 0.0f;
    float spawn_y = 0.0f;
    ( void ) instance;
    ( void ) spawn_x;
    ( void ) spawn_y;

    // auto renderer = world.get_modules().resolve<nc::IRenderService>();
    //  if (renderer) {
    //      auto camera = renderer->get_main_camera().lock();
    //      if (camera) {
    //          auto cam_pos = camera->get_position();
    //          spawn_x = cam_pos.x + nc::Random::rand_float(-3.0f, 3.0f);
    //          spawn_y = cam_pos.y + nc::Random::rand_float(-3.0f, 3.0f);
    //      }
    //  }

    // auto &transform = world.emplace<nc::TransformComponent>(instance, nc::Vec2(spawn_x, spawn_y), 0.0f,
    //                                                            nc::Vec2(species->genes.size,
    //                                                            species->genes.size));
    // world.emplace<nc::RigidbodyComponent>(instance);

    // auto &organism = world.emplace<OrganismComponent>(instance, species);
    // organism.entity = &instance;
    // organism.species_id = species->entity->id;
    // organism.cur_energy = organism.genome.energy_capacity;
    // organism.fitness = 0;
    // reg.track_organism(organism);
    // species->population_count++;

    // auto &ai = world.emplace<OrganismAIComponent>(instance, organism.genome.speed, 1.5f);
    // ai.entity = &instance;

    // auto &circle = world.emplace<nc::TempCircleComponent>(instance);
    // circle.radius = organism.genome.size / 2.0f;
    // circle.color = organism.genome.membrane_color;
    // circle.filled = true;
    // circle.edge = false;

    // return organism;
    return OrganismComponent{};
}

} // namespace OrganismFactory
