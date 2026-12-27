#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"

namespace MakersDozen::Vehicles {

/// How the metal has moved at one place.
struct Dent {
    /// From where it was on the undamaged vehicle, in metres.
    Junk::Core::Vec3 m_shift{};
    /// How crumpled it is, from 0 to 1.
    float m_crumple = 0.0f;

    friend constexpr bool operator==(const Dent&, const Dent&) = default;
};

/// How a vehicle is bent out of shape: the shifts of a lattice of places around it, between which everything on the
/// vehicle follows. The nose and the tail give way easily, and the cabin hardly does.
class DentField final {
public:
    /// How many places the lattice has along x, y and z.
    static constexpr std::size_t ACROSS = 6;
    static constexpr std::size_t UP = 5;
    static constexpr std::size_t ALONG = 14;
    /// The farthest a place moves, in metres.
    static constexpr float DEEPEST = 0.55f;

    /// An undamaged vehicle with the measures `frame`.
    explicit DentField(const VehicleFrame& frame);

    /// Pushes what is within `radius` of `point` by `push`, in metres and in the space of the `VehicleFrame`, and what
    /// is behind it along with it: metal gathers in front of the cabin instead of passing through itself.
    void push(const Junk::Core::Vec3& point, const Junk::Core::Vec3& push, float radius);

    /// Straightens everything.
    void repair();

    /// How what was at `point` on the undamaged vehicle has moved.
    [[nodiscard]] Dent at(const Junk::Core::Vec3& point) const;
    [[nodiscard]] bool isDented() const noexcept;

    /// The first place of the lattice, and how far apart its places are along each axis.
    [[nodiscard]] const Junk::Core::Vec3& corner() const noexcept;
    [[nodiscard]] const Junk::Core::Vec3& spacing() const noexcept;
    /// The dents at the places of the lattice, x running fastest and z slowest.
    [[nodiscard]] std::span<const Dent> dents() const noexcept;

private:
    /// Moves places next to each other apart again where metal would pass through itself.
    void gather();

    Junk::Core::Vec3 m_corner{};
    Junk::Core::Vec3 m_spacing{};
    std::vector<Dent> m_dents;
    /// How easily each place moves, from 0 to 1.
    std::vector<float> m_softness;
    bool m_isDented = false;
};

}  // namespace MakersDozen::Vehicles
