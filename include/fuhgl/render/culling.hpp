#pragma once

/// @file culling.hpp
/// @brief GpuCuller (F34): GPU frustum culling of instanced draws + indirect rendering.
///
/// One compute shader (GL 4.3) tests the world-space bounding sphere of every instance
/// (math::Frustum planes + math::transformSphere) against the camera frustum, compacts
/// the visible model matrices into an SSBO (which is simultaneously the divisor-1
/// instance-attribute buffer, locations 4..7 like Mesh::setInstanceData) and writes the
/// visible count into a DrawElementsIndirect/DrawArraysIndirect command via an atomic.
/// draw() then issues a single indirect instanced draw — no per-instance CPU work.

#include "../gl/buffer.hpp"
#include "../gl/program.hpp"
#include "../gl/shader.hpp"
#include "../gl/vao.hpp"
#include "../math/frustum.hpp"
#include "mesh.hpp"

#include <memory>

/// @brief Feature macro: GpuCuller distance bands + shared bounding sphere (F49, LOD batches).
#define FUHGL_GPU_CULLER_F49 1

namespace fuhgl::render {

/// @brief GPU culler for one mesh with up to maxInstances instances (PIMPL, movable).
class GpuCuller {
public:
    GpuCuller();
    ~GpuCuller();

    GpuCuller(const GpuCuller&) = delete;
    GpuCuller& operator=(const GpuCuller&) = delete;
    GpuCuller(GpuCuller&&) noexcept;
    GpuCuller& operator=(GpuCuller&&) noexcept;

    /// @brief Creates the GL objects and compiles the cull compute shader.
    /// Requires GL >= 4.3; returns false otherwise (isReady() == false).
    bool create(int maxInstances);
    bool isReady() const { return ready_; }
    int maxInstances() const { return maxInstances_; }

    /// @brief Selects the mesh drawn per visible instance. The mesh must use the
    /// standard layout (attribs 0..3, MeshData::kVertexBytes stride); indexed or not.
    /// Captures vertex/index counts and the object-space bounding sphere.
    void setMesh(const Mesh& mesh);

    /// @brief Uploads per-instance model matrices (count <= maxInstances). The mesh's
    /// bounding sphere is attached to every instance.
    void setInstances(const math::Mat4* models, int count);
    int instanceCount() const { return instanceCount_; }

    /// @brief Runs the culling compute for the given view-projection: resets the atomic
    /// counter, dispatches, and barriers the command + instance-attribute writes.
    void cull(const math::Mat4& viewProj);
    /// @brief F49: additionally keeps only instances whose world bounding-sphere centre lies at
    /// a camera distance in [minDist, maxDist) (setDistanceRange) — one culler per LOD level
    /// with adjacent bands partitions the instances exactly.
    void cull(const math::Mat4& viewProj, const math::Vec3& cameraPos);
    /// @brief F49: distance band for cull(viewProj, cameraPos); default [0, +inf).
    void setDistanceRange(float minDist, float maxDist) { minDist_ = minDist; maxDist_ = maxDist; }
    /// @brief F49: object-space bounding sphere used for every instance (overrides the one
    /// captured by setMesh(); set it before setInstances(). LOD levels share level 0's sphere
    /// so their distance bands agree).
    void setBoundingSphere(const math::Vec4& sphere) { sphere_ = sphere; }

    /// @brief Issues the indirect draw: one instanced draw whose instanceCount is the
    /// GPU-written visible count. The currently bound program must read the per-instance
    /// model matrix from attributes 4..7 (mat4 aInstanceModel, divisor 1).
    void draw() const;

    /// @brief Visible instance count of the last cull() (reads the atomic counter back).
    int lastVisibleCount();

    /// @brief Raw indirect command buffer (GL_DRAW_INDIRECT_BUFFER), e.g. for tests.
    const Buffer& commandBuffer() const { return cmd_; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    bool ready_ = false;
    int maxInstances_ = 0;
    int instanceCount_ = 0;
    // mesh info
    gl::GLsizei vertexCount_ = 0;
    gl::GLsizei indexCount_ = 0;
    gl::GLenum indexType_ = gl::GL_UNSIGNED_INT;
    bool indexed_ = false;
    math::Vec4 sphere_{0.f, 0.f, 0.f, 1.f};
    float minDist_ = 0.f, maxDist_ = 3.0e38f; ///< F49 distance band
    // GL objects
    Program prog_;
    Buffer items_{Buffer::Target::ShaderStorage};  ///< binding 0: Item[]
    Buffer models_{Buffer::Target::ShaderStorage}; ///< binding 1: mat4[] (also attrib buffer)
    Buffer cmd_{Buffer::Target::DrawIndirect};     ///< binding 2: command + atomic counter
    VertexArray vao_;
};

} // namespace fuhgl::render
