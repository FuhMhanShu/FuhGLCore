#pragma once

/// @file simplify.hpp
/// @brief Mesh simplification (F47): turn a detailed MeshData into a low-poly MeshData.
///
/// - simplifyMesh(): quadric error metric (Garland/Heckbert) half-edge collapse. Topology
///   is built on welded positions, so UV/normal seams do not block the reduction; output
///   vertices are a subset of the input vertices (attributes are never smeared). Borders
///   (open edges) only collapse along themselves, link condition + flip test keep the
///   result manifold and correctly oriented. Best quality, O(n log n).
///   SimplifyOptions::preserveDetail also keeps colour borders, hard edges and UV layout.
/// - reduceMesh(): "fewer triangles, same look" in one call. Finds the triangle count itself.
/// - clusterSimplify(): vertex clustering on a uniform grid (Rossignac/Borrel). Very fast,
///   O(n), lower quality — for far LODs of huge generated meshes or impostor-like levels.
/// - flatShaded(): per-face normals (+ optional per-face color) for the faceted
///   "low poly" look; lowPoly() = simplifyMesh() + flatShaded().
/// - buildLodChain() / makeLodMesh(): ready-made LOD levels (F41) from one mesh.
///
/// Everything except makeLodMesh() is pure CPU (no GL context needed) and can run on a
/// worker thread while the world is being generated.

#include "lod.hpp"
#include "mesh.hpp"

#include <cstddef>
#include <vector>

namespace fuhgl::render {

/// @brief Options for simplifyMesh().
struct SimplifyOptions {
    /// Fraction of triangles to keep (0..1]; ignored when targetTriangles > 0.
    float targetRatio = 0.5f;
    /// Absolute triangle budget (0 = use targetRatio).
    std::size_t targetTriangles = 0;
    /// Stop once the next collapse would move the surface by more than this distance
    /// (object-space units, RMS quadric distance). 0 = no limit (only the budget counts).
    float maxError = 0.f;
    /// true: border vertices never move (open edges / terrain chunk edges stay crack-free).
    /// false: borders may collapse along themselves (weighted border planes keep the shape).
    bool lockBorders = false;
    /// Welding tolerance for topology, relative to the bounding-box diagonal.
    float weldEpsilon = 1e-6f;
    /// Reject collapses that would turn a triangle by more than ~80 degrees.
    bool preventFlips = true;
    /// How much vertex colour, normals (hard edges) and UVs count next to the shape.
    /// 0 = shape only (fastest), 1 = recommended, higher = keep more surface detail and give up
    /// more shape at the same budget. With > 0, maxError limits shape and detail together.
    float preserveDetail = 0.f;
};

/// @brief Result statistics of simplifyMesh() / clusterSimplify().
struct SimplifyStats {
    std::size_t trianglesIn = 0, trianglesOut = 0;
    std::size_t verticesIn = 0, verticesOut = 0;
    /// Largest shape error that was accepted (object-space distance, 0 for clustering).
    float maxError = 0.f;
};

/// @brief QEM simplification (see file comment). Input may be indexed or not (then every
/// 3 vertices form a triangle). Output is always indexed. Degenerate input triangles are
/// dropped. Returns a copy of the (indexed) input when nothing can be removed.
MeshData simplifyMesh(const MeshData& in, const SimplifyOptions& opt = {},
                      SimplifyStats* stats = nullptr);

/// @brief simplifyMesh() for the frames of one vertex animation: decides on the first frame and
/// removes the same vertices everywhere, so nothing flickers and the cost is that of one mesh.
/// Vertices only count as one point when they coincide in every frame (a closed lid does not
/// grow onto its box). Frames that do not share vertex count and indices are simplified one by one.
/// `stats` describes the first frame.
std::vector<MeshData> simplifyFrames(const std::vector<MeshData>& frames, const SimplifyOptions& opt = {},
                                     SimplifyStats* stats = nullptr);

/// @brief Options for reduceMesh().
struct ReduceOptions {
    /// Allowed change relative to the bounding-box diagonal (0.001 = 1 mm on a 1 m object).
    /// An estimate that steers the reduction, not a guaranteed upper bound. Smaller = finer.
    float tolerance = 0.0005f;
    /// Hard triangle budget, 0 = none. When the tolerance alone leaves more triangles, the
    /// mesh is reduced further and may then change more than `tolerance`.
    std::size_t maxTriangles = 0;
    float preserveDetail = 1.f;   ///< see SimplifyOptions::preserveDetail
    bool lockBorders = false;     ///< see SimplifyOptions::lockBorders
};

/// @brief Fewer triangles with little visible loss: flat areas become coarse, while curves, edges
/// and colour borders stay fine. No target count needed. Pure CPU; call it once
/// while loading, not per frame. Keep the original for collision.
MeshData reduceMesh(const MeshData& in, const ReduceOptions& opt = {},
                    SimplifyStats* stats = nullptr);

/// @brief Vertex clustering on a grid with cubic cells of edge `cellSize` (object space).
/// Every cell becomes one vertex (attribute average, normal renormalized); triangles that
/// collapse into fewer than 3 cells or duplicate another triangle are removed.
MeshData clusterSimplify(const MeshData& in, float cellSize, SimplifyStats* stats = nullptr);

/// @brief Cell size for clusterSimplify() so that the bounding box is split into about
/// `cellsAlongDiagonal` cells along its longest axis.
float clusterCellSize(const MeshData& in, int cellsAlongLongestAxis);

/// @brief Faceted copy: un-indexes the mesh and gives every triangle its face normal.
/// averageFaceColor = true also flattens the vertex color per face (classic low-poly style).
MeshData flatShaded(const MeshData& in, bool averageFaceColor = true);

/// @brief Recomputes smooth, area-weighted vertex normals in place (vertices sharing a
/// position within weldEpsilon * bbox diagonal share a normal; hard edges are lost).
void computeSmoothNormals(MeshData& data, float weldEpsilon = 1e-6f);

/// @brief Options for lowPoly().
struct LowPolyOptions {
    float targetRatio = 0.25f;          ///< see SimplifyOptions::targetRatio
    std::size_t targetTriangles = 0;    ///< see SimplifyOptions::targetTriangles
    bool flat = true;                   ///< faceted output (flatShaded)
    bool averageFaceColor = true;       ///< flat only: one color per face
    bool lockBorders = false;           ///< see SimplifyOptions::lockBorders
};

/// @brief One-call "make this mesh low poly": simplifyMesh() + optional flatShaded().
MeshData lowPoly(const MeshData& in, const LowPolyOptions& opt = {},
                 SimplifyStats* stats = nullptr);

/// @brief LOD chain on the CPU: level 0 = the (indexed) input, level i has about
/// ratioPerLevel^i of the triangles (each level simplified from the input, never from a
/// previous level, so the error does not accumulate). Stops early when a level would not
/// get smaller. levels is clamped to [1, 8]. preserveDetail: see SimplifyOptions.
std::vector<MeshData> buildLodChain(const MeshData& in, int levels, float ratioPerLevel = 0.5f,
                                    bool lockBorders = false, float preserveDetail = 0.f);

/// @brief Uploads buildLodChain() as a LodMesh with LodMesh::defaultDistances (screen
/// fractions 0.5, 0.25, 0.125, ... of the level-0 bounding sphere). Needs a current GL
/// context. Returns an empty LodMesh on failure.
LodMesh makeLodMesh(const MeshData& in, int levels, float ratioPerLevel = 0.5f,
                    float fovYDeg = 60.f, bool lockBorders = false,
                    float preserveDetail = 0.f);

/// @brief Triangle count of MeshData (indexed or not).
std::size_t triangleCount(const MeshData& data);

} // namespace fuhgl::render
