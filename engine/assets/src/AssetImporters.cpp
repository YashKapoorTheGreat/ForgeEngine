#include "forge/assets/AssetImporters.hpp"

#include "forge/platform/FileSystem.hpp"

#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>

namespace forge::assets {

namespace {

std::optional<TextureData> LoadGltfImage(const cgltf_image* image,
                                         const std::filesystem::path& gltfDir) {
    if (image == nullptr) {
        return std::nullopt;
    }
    if (image->buffer_view != nullptr && image->buffer_view->buffer != nullptr &&
        image->buffer_view->buffer->data != nullptr) {
        const auto* ptr = static_cast<const std::uint8_t*>(image->buffer_view->buffer->data) +
                          image->buffer_view->offset;
        return LoadTextureFromMemory(std::span<const std::uint8_t>(ptr, image->buffer_view->size));
    }
    if (image->uri != nullptr) {
        std::string uri(image->uri);
        if (uri.rfind("data:", 0) == 0) {
            return std::nullopt;
        }
        return LoadTextureFromFile(gltfDir / uri);
    }
    return std::nullopt;
}

} // namespace

std::optional<TextureData> LoadTextureFromFile(const std::filesystem::path& path) {
    auto bytes = forge::platform::FileSystem::ReadBinaryFile(path);
    if (!bytes.has_value()) {
        return std::nullopt;
    }
    return LoadTextureFromMemory(*bytes);
}

std::optional<TextureData> LoadTextureFromMemory(std::span<const std::uint8_t> encodedBytes) {
    if (encodedBytes.empty()) {
        return std::nullopt;
    }
    int w = 0;
    int h = 0;
    int comp = 0;
    stbi_uc* pixels = stbi_load_from_memory(encodedBytes.data(),
                                            static_cast<int>(encodedBytes.size()), &w, &h, &comp, 4);
    if (pixels == nullptr || w <= 0 || h <= 0) {
        return std::nullopt;
    }

    TextureData tex;
    tex.width = static_cast<std::uint32_t>(w);
    tex.height = static_cast<std::uint32_t>(h);
    const std::size_t size = static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4U;
    tex.rgbaPixels.assign(pixels, pixels + size);
    stbi_image_free(pixels);
    return tex;
}

bool SavePngFile(const std::filesystem::path& path,
                 std::uint32_t width,
                 std::uint32_t height,
                 std::span<const std::uint8_t> rgbaPixels) {
    if (path.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    const std::string pathStr = path.string();
    return stbi_write_png(pathStr.c_str(), static_cast<int>(width), static_cast<int>(height), 4,
                          rgbaPixels.data(), static_cast<int>(width * 4U)) != 0;
}

std::optional<GltfModelAsset> LoadGltfModel(const std::filesystem::path& path) {
    const std::string pathStr = path.string();
    cgltf_options options{};
    cgltf_data* data = nullptr;
    if (cgltf_parse_file(&options, pathStr.c_str(), &data) != cgltf_result_success) {
        return std::nullopt;
    }
    if (cgltf_load_buffers(&options, data, pathStr.c_str()) != cgltf_result_success) {
        cgltf_free(data);
        return std::nullopt;
    }

    GltfModelAsset model;
    const std::filesystem::path gltfDir = path.parent_path();
    bool materialLoaded = false;

    for (cgltf_size m = 0; m < data->meshes_count; ++m) {
        const cgltf_mesh& gltfMesh = data->meshes[m];
        for (cgltf_size p = 0; p < gltfMesh.primitives_count; ++p) {
            const cgltf_primitive& prim = gltfMesh.primitives[p];
            if (prim.type != cgltf_primitive_type_triangles) {
                continue;
            }
            const cgltf_accessor* posAcc = nullptr;
            const cgltf_accessor* normAcc = nullptr;
            const cgltf_accessor* uvAcc = nullptr;
            const cgltf_accessor* tanAcc = nullptr;
            const cgltf_accessor* jointAcc = nullptr;
            const cgltf_accessor* weightAcc = nullptr;
            for (cgltf_size a = 0; a < prim.attributes_count; ++a) {
                const auto& attr = prim.attributes[a];
                if (attr.type == cgltf_attribute_type_position) {
                    posAcc = attr.data;
                } else if (attr.type == cgltf_attribute_type_normal) {
                    normAcc = attr.data;
                } else if (attr.type == cgltf_attribute_type_texcoord && attr.index == 0) {
                    uvAcc = attr.data;
                } else if (attr.type == cgltf_attribute_type_tangent) {
                    tanAcc = attr.data;
                } else if (attr.type == cgltf_attribute_type_joints && attr.index == 0) {
                    jointAcc = attr.data;
                } else if (attr.type == cgltf_attribute_type_weights && attr.index == 0) {
                    weightAcc = attr.data;
                }
            }
            if (posAcc == nullptr) {
                continue;
            }

            if (jointAcc != nullptr && weightAcc != nullptr) {
                model.mesh.hasSkin = true;
            }

            const std::uint32_t baseVertex = static_cast<std::uint32_t>(model.mesh.vertices.size());
            model.mesh.vertices.resize(baseVertex + posAcc->count);
            for (cgltf_size i = 0; i < posAcc->count; ++i) {
                Vertex& v = model.mesh.vertices[baseVertex + i];
                cgltf_float p3[3]{};
                cgltf_accessor_read_float(posAcc, i, p3, 3);
                v.position = {p3[0], p3[1], p3[2]};
                if (normAcc != nullptr) {
                    cgltf_float n3[3]{};
                    cgltf_accessor_read_float(normAcc, i, n3, 3);
                    v.normal = {n3[0], n3[1], n3[2]};
                }
                if (uvAcc != nullptr) {
                    cgltf_float uv2[2]{};
                    cgltf_accessor_read_float(uvAcc, i, uv2, 2);
                    v.uv = {uv2[0], uv2[1]};
                }
                if (tanAcc != nullptr) {
                    cgltf_float t4[4]{};
                    cgltf_accessor_read_float(tanAcc, i, t4, 4);
                    v.tangent = {t4[0], t4[1], t4[2], t4[3]};
                }
                if (jointAcc != nullptr && weightAcc != nullptr) {
                    cgltf_uint j4[4]{};
                    cgltf_float w4[4]{};
                    cgltf_accessor_read_uint(jointAcc, i, j4, 4);
                    cgltf_accessor_read_float(weightAcc, i, w4, 4);
                    v.joints = {static_cast<int>(j4[0]), static_cast<int>(j4[1]),
                                static_cast<int>(j4[2]), static_cast<int>(j4[3])};
                    v.weights = {w4[0], w4[1], w4[2], w4[3]};
                }
            }

            if (prim.indices != nullptr) {
                for (cgltf_size i = 0; i < prim.indices->count; ++i) {
                    model.mesh.indices.push_back(
                        baseVertex +
                        static_cast<std::uint32_t>(cgltf_accessor_read_index(prim.indices, i)));
                }
            } else {
                for (cgltf_size i = 0; i < posAcc->count; ++i) {
                    model.mesh.indices.push_back(baseVertex + static_cast<std::uint32_t>(i));
                }
            }

            if (!materialLoaded && prim.material != nullptr) {
                materialLoaded = true;
                const cgltf_material* mat = prim.material;
                if (mat->has_pbr_metallic_roughness) {
                    const auto& pbr = mat->pbr_metallic_roughness;
                    model.material.baseColor = {pbr.base_color_factor[0], pbr.base_color_factor[1],
                                                pbr.base_color_factor[2], pbr.base_color_factor[3]};
                    model.material.metallic = pbr.metallic_factor;
                    model.material.roughness = pbr.roughness_factor;
                    if (pbr.base_color_texture.texture != nullptr) {
                        model.material.albedoTex =
                            LoadGltfImage(pbr.base_color_texture.texture->image, gltfDir);
                    }
                    if (pbr.metallic_roughness_texture.texture != nullptr) {
                        model.material.metallicRoughnessTex =
                            LoadGltfImage(pbr.metallic_roughness_texture.texture->image, gltfDir);
                    }
                }
                if (mat->normal_texture.texture != nullptr) {
                    model.material.normalTex =
                        LoadGltfImage(mat->normal_texture.texture->image, gltfDir);
                }
                if (mat->occlusion_texture.texture != nullptr) {
                    model.material.aoTex =
                        LoadGltfImage(mat->occlusion_texture.texture->image, gltfDir);
                }
                model.material.emissiveColor = {mat->emissive_factor[0], mat->emissive_factor[1],
                                                mat->emissive_factor[2]};
                if (mat->emissive_texture.texture != nullptr) {
                    model.material.emissiveTex =
                        LoadGltfImage(mat->emissive_texture.texture->image, gltfDir);
                }
            }
        }
    }

    // Skeleton joints
    std::unordered_map<const cgltf_node*, int> nodeToJoint;
    if (data->skins_count > 0) {
        const cgltf_skin& skin = data->skins[0];
        model.joints.resize(skin.joints_count);
        for (cgltf_size j = 0; j < skin.joints_count; ++j) {
            nodeToJoint[skin.joints[j]] = static_cast<int>(j);
        }
        for (cgltf_size j = 0; j < skin.joints_count; ++j) {
            const cgltf_node* node = skin.joints[j];
            SkeletonJoint& joint = model.joints[j];
            joint.name = node->name != nullptr ? node->name : ("Joint_" + std::to_string(j));
            if (node->parent != nullptr && nodeToJoint.count(node->parent) > 0) {
                joint.parentIndex = nodeToJoint[node->parent];
            }
            if (node->has_translation) {
                joint.bindPose.position = {node->translation[0], node->translation[1],
                                           node->translation[2]};
            }
            if (node->has_rotation) {
                joint.bindPose.rotation = {node->rotation[3], node->rotation[0], node->rotation[1],
                                           node->rotation[2]};
            }
            if (node->has_scale) {
                joint.bindPose.scale = {node->scale[0], node->scale[1], node->scale[2]};
            }
            if (skin.inverse_bind_matrices != nullptr) {
                cgltf_float mat16[16]{};
                cgltf_accessor_read_float(skin.inverse_bind_matrices, j, mat16, 16);
                std::memcpy(glm::value_ptr(joint.inverseBindMatrix), mat16, sizeof(mat16));
            }
        }
    }

    // Animations
    for (cgltf_size a = 0; a < data->animations_count; ++a) {
        const cgltf_animation& anim = data->animations[a];
        AnimationClip clip;
        clip.name = anim.name != nullptr ? anim.name : ("Clip_" + std::to_string(a));
        clip.duration = 0.0f;

        std::unordered_map<int, std::size_t> jointToChannel;
        for (cgltf_size c = 0; c < anim.channels_count; ++c) {
            const cgltf_animation_channel& ch = anim.channels[c];
            if (ch.target_node == nullptr || nodeToJoint.count(ch.target_node) == 0 ||
                ch.sampler == nullptr) {
                continue;
            }
            const int jIdx = nodeToJoint[ch.target_node];
            if (jointToChannel.count(jIdx) == 0) {
                jointToChannel[jIdx] = clip.channels.size();
                JointAnimationChannel jc;
                jc.jointIndex = jIdx;
                clip.channels.push_back(std::move(jc));
            }
            JointAnimationChannel& outCh = clip.channels[jointToChannel[jIdx]];
            const cgltf_accessor* inAcc = ch.sampler->input;
            const cgltf_accessor* outAcc = ch.sampler->output;

            for (cgltf_size k = 0; k < inAcc->count; ++k) {
                cgltf_float t = 0.0f;
                cgltf_accessor_read_float(inAcc, k, &t, 1);
                clip.duration = std::max(clip.duration, t);

                if (ch.target_path == cgltf_animation_path_type_translation) {
                    cgltf_float v[3]{};
                    cgltf_accessor_read_float(outAcc, k, v, 3);
                    outCh.translations.push_back({t, {v[0], v[1], v[2]}});
                } else if (ch.target_path == cgltf_animation_path_type_rotation) {
                    cgltf_float q[4]{};
                    cgltf_accessor_read_float(outAcc, k, q, 4);
                    outCh.rotations.push_back({t, {q[3], q[0], q[1], q[2]}});
                } else if (ch.target_path == cgltf_animation_path_type_scale) {
                    cgltf_float s[3]{};
                    cgltf_accessor_read_float(outAcc, k, s, 3);
                    outCh.scales.push_back({t, {s[0], s[1], s[2]}});
                }
            }
        }
        if (!clip.channels.empty()) {
            model.animations.push_back(std::move(clip));
        }
    }

    cgltf_free(data);
    if (model.mesh.vertices.empty()) {
        return std::nullopt;
    }
    model.mesh.RecalculateBounds();
    model.mesh.ComputeTangents();
    return model;
}

std::optional<MeshData> LoadGltfMesh(const std::filesystem::path& path) {
    auto model = LoadGltfModel(path);
    if (!model.has_value()) {
        return std::nullopt;
    }
    return std::move(model->mesh);
}

std::optional<FontAtlasData> LoadFontAtlas(const std::filesystem::path& ttfPath, float pixelHeight) {
    auto bytes = forge::platform::FileSystem::ReadBinaryFile(ttfPath);
    if (!bytes.has_value()) {
        return std::nullopt;
    }

    FontAtlasData atlas;
    atlas.width = 512;
    atlas.height = 512;
    atlas.pixelHeight = pixelHeight;
    atlas.alphaPixels.resize(static_cast<std::size_t>(atlas.width) * atlas.height);

    stbtt_bakedchar baked[96]{};
    const int res = stbtt_BakeFontBitmap(bytes->data(), 0, pixelHeight, atlas.alphaPixels.data(),
                                         static_cast<int>(atlas.width),
                                         static_cast<int>(atlas.height), 32, 96, baked);
    if (res <= 0) {
        return std::nullopt;
    }

    for (std::size_t i = 0; i < 96; ++i) {
        const auto& b = baked[i];
        atlas.asciiGlyphs[i] = {
            b.xoff,
            b.yoff,
            b.xoff + static_cast<float>(b.x1 - b.x0),
            b.yoff + static_cast<float>(b.y1 - b.y0),
            static_cast<float>(b.x0) / static_cast<float>(atlas.width),
            static_cast<float>(b.y0) / static_cast<float>(atlas.height),
            static_cast<float>(b.x1) / static_cast<float>(atlas.width),
            static_cast<float>(b.y1) / static_cast<float>(atlas.height),
            b.xadvance};
    }
    return atlas;
}

MeshData CreateCubeMesh(float h) {
    MeshData mesh;
    const forge::math::Vec3 normals[6] = {
        {0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
    const forge::math::Vec3 tangents[6] = {
        {1, 0, 0}, {-1, 0, 0}, {0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {1, 0, 0}};
    const forge::math::Vec3 bitangents[6] = {
        {0, 1, 0}, {0, 1, 0}, {0, 1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}};

    for (std::uint32_t f = 0; f < 6; ++f) {
        const auto n = normals[f];
        const auto t = tangents[f];
        const auto b = bitangents[f];
        const std::uint32_t base = static_cast<std::uint32_t>(mesh.vertices.size());

        Vertex v0, v1, v2, v3;
        v0.position = (n - t - b) * h; v0.normal = n; v0.uv = {0.0f, 0.0f}; v0.tangent = {t, 1.0f};
        v1.position = (n + t - b) * h; v1.normal = n; v1.uv = {1.0f, 0.0f}; v1.tangent = {t, 1.0f};
        v2.position = (n + t + b) * h; v2.normal = n; v2.uv = {1.0f, 1.0f}; v2.tangent = {t, 1.0f};
        v3.position = (n - t + b) * h; v3.normal = n; v3.uv = {0.0f, 1.0f}; v3.tangent = {t, 1.0f};
        mesh.vertices.insert(mesh.vertices.end(), {v0, v1, v2, v3});
        mesh.indices.insert(mesh.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }
    mesh.RecalculateBounds();
    return mesh;
}

MeshData CreatePlaneMesh(float width, float depth) {
    MeshData mesh;
    const float hw = width * 0.5f;
    const float hd = depth * 0.5f;
    const forge::math::Vec3 n{0.0f, 1.0f, 0.0f};
    const forge::math::Vec4 t{1.0f, 0.0f, 0.0f, 1.0f};
    Vertex v0, v1, v2, v3;
    v0.position = {-hw, 0.0f, hd}; v0.normal = n; v0.uv = {0.0f, 0.0f}; v0.tangent = t;
    v1.position = {hw, 0.0f, hd};  v1.normal = n; v1.uv = {4.0f, 0.0f}; v1.tangent = t;
    v2.position = {hw, 0.0f, -hd}; v2.normal = n; v2.uv = {4.0f, 4.0f}; v2.tangent = t;
    v3.position = {-hw, 0.0f, -hd};v3.normal = n; v3.uv = {0.0f, 4.0f}; v3.tangent = t;
    mesh.vertices = {v0, v1, v2, v3};
    mesh.indices = {0, 1, 2, 0, 2, 3};
    mesh.RecalculateBounds();
    return mesh;
}

MeshData CreateSphereMesh(float radius, std::uint32_t stacks, std::uint32_t slices) {
    MeshData mesh;
    for (std::uint32_t i = 0; i <= stacks; ++i) {
        const float v = static_cast<float>(i) / static_cast<float>(stacks);
        const float phi = v * forge::math::kPi;
        for (std::uint32_t j = 0; j <= slices; ++j) {
            const float u = static_cast<float>(j) / static_cast<float>(slices);
            const float theta = u * 2.0f * forge::math::kPi;

            const forge::math::Vec3 n{
                std::sin(phi) * std::cos(theta),
                std::cos(phi),
                std::sin(phi) * std::sin(theta)};
            const forge::math::Vec3 tang =
                glm::normalize(forge::math::Vec3(-std::sin(theta), 0.0f, std::cos(theta)));
            Vertex vert;
            vert.position = n * radius;
            vert.normal = n;
            vert.uv = {u, v};
            vert.tangent = {tang, 1.0f};
            mesh.vertices.push_back(vert);
        }
    }

    const std::uint32_t stride = slices + 1;
    for (std::uint32_t i = 0; i < stacks; ++i) {
        for (std::uint32_t j = 0; j < slices; ++j) {
            const std::uint32_t a = i * stride + j;
            const std::uint32_t b = (i + 1) * stride + j;
            const std::uint32_t c = (i + 1) * stride + (j + 1);
            const std::uint32_t d = i * stride + (j + 1);
            mesh.indices.insert(mesh.indices.end(), {a, d, b, b, d, c});
        }
    }
    mesh.RecalculateBounds();
    return mesh;
}

MeshData CreateCylinderMesh(float radius, float height, std::uint32_t slices) {
    MeshData mesh;
    const float hh = height * 0.5f;
    for (std::uint32_t i = 0; i <= slices; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(slices);
        const float ang = u * 2.0f * forge::math::kPi;
        const float cx = std::cos(ang);
        const float cz = std::sin(ang);
        const forge::math::Vec3 n{cx, 0.0f, cz};
        const forge::math::Vec4 tang{-cz, 0.0f, cx, 1.0f};

        Vertex vBot, vTop;
        vBot.position = {cx * radius, -hh, cz * radius};
        vBot.normal = n;
        vBot.uv = {u, 0.0f};
        vBot.tangent = tang;
        vTop.position = {cx * radius, hh, cz * radius};
        vTop.normal = n;
        vTop.uv = {u, 1.0f};
        vTop.tangent = tang;
        mesh.vertices.push_back(vBot);
        mesh.vertices.push_back(vTop);
    }
    for (std::uint32_t i = 0; i < slices; ++i) {
        const std::uint32_t b0 = i * 2;
        const std::uint32_t t0 = b0 + 1;
        const std::uint32_t b1 = b0 + 2;
        const std::uint32_t t1 = b0 + 3;
        mesh.indices.insert(mesh.indices.end(), {b0, t0, b1, b1, t0, t1});
    }

    // Top and bottom caps (outward CCW)
    const std::uint32_t topCenterIdx = static_cast<std::uint32_t>(mesh.vertices.size());
    Vertex topCenter;
    topCenter.position = {0.0f, hh, 0.0f};
    topCenter.normal = {0.0f, 1.0f, 0.0f};
    topCenter.uv = {0.5f, 0.5f};
    topCenter.tangent = {1.0f, 0.0f, 0.0f, 1.0f};
    mesh.vertices.push_back(topCenter);

    const std::uint32_t botCenterIdx = static_cast<std::uint32_t>(mesh.vertices.size());
    Vertex botCenter;
    botCenter.position = {0.0f, -hh, 0.0f};
    botCenter.normal = {0.0f, -1.0f, 0.0f};
    botCenter.uv = {0.5f, 0.5f};
    botCenter.tangent = {1.0f, 0.0f, 0.0f, 1.0f};
    mesh.vertices.push_back(botCenter);

    const std::uint32_t capRingStart = static_cast<std::uint32_t>(mesh.vertices.size());
    for (std::uint32_t i = 0; i <= slices; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(slices);
        const float ang = u * 2.0f * forge::math::kPi;
        const float cx = std::cos(ang);
        const float cz = std::sin(ang);

        Vertex vt;
        vt.position = {cx * radius, hh, cz * radius};
        vt.normal = {0.0f, 1.0f, 0.0f};
        vt.uv = {cx * 0.5f + 0.5f, cz * 0.5f + 0.5f};
        vt.tangent = {1.0f, 0.0f, 0.0f, 1.0f};
        mesh.vertices.push_back(vt);

        Vertex vb;
        vb.position = {cx * radius, -hh, cz * radius};
        vb.normal = {0.0f, -1.0f, 0.0f};
        vb.uv = {cx * 0.5f + 0.5f, cz * 0.5f + 0.5f};
        vb.tangent = {1.0f, 0.0f, 0.0f, 1.0f};
        mesh.vertices.push_back(vb);
    }
    for (std::uint32_t i = 0; i < slices; ++i) {
        const std::uint32_t t0 = capRingStart + i * 2;
        const std::uint32_t b0 = t0 + 1;
        const std::uint32_t t1 = t0 + 2;
        const std::uint32_t b1 = t0 + 3;
        mesh.indices.insert(mesh.indices.end(), {topCenterIdx, t1, t0});
        mesh.indices.insert(mesh.indices.end(), {botCenterIdx, b0, b1});
    }
    mesh.RecalculateBounds();
    return mesh;
}

PbrMaterialAsset CreateProceduralGridMaterial(std::uint32_t size) {
    PbrMaterialAsset mat;
    TextureData albedo{size, size, std::vector<std::uint8_t>(size * size * 4U)};
    TextureData normal{size, size, std::vector<std::uint8_t>(size * size * 4U)};
    TextureData mr{size, size, std::vector<std::uint8_t>(size * size * 4U)};
    TextureData ao{size, size, std::vector<std::uint8_t>(size * size * 4U)};

    for (std::uint32_t y = 0; y < size; ++y) {
        for (std::uint32_t x = 0; x < size; ++x) {
            const std::size_t idx = (static_cast<std::size_t>(y) * size + x) * 4U;
            const std::uint32_t cellX = (x * 4U) / size;
            const std::uint32_t cellY = (y * 4U) / size;
            const bool dark = ((cellX + cellY) % 2U) == 0U;
            const std::uint32_t borderX = x % (size / 4U);
            const std::uint32_t borderY = y % (size / 4U);
            const bool seam = borderX < 3U || borderY < 3U;

            const std::uint8_t base = seam ? 48U : (dark ? 78U : 128U);
            albedo.rgbaPixels[idx + 0] = base;
            albedo.rgbaPixels[idx + 1] = static_cast<std::uint8_t>(base + 4U);
            albedo.rgbaPixels[idx + 2] = static_cast<std::uint8_t>(base + 10U);
            albedo.rgbaPixels[idx + 3] = 255U;

            // Subtle normal bevel along tile seams
            float nx = 0.0f;
            float ny = 0.0f;
            if (borderX == 0 || borderX == 1) {
                nx = -0.45f;
            } else if (borderX == (size / 4U) - 1) {
                nx = 0.45f;
            }
            if (borderY == 0 || borderY == 1) {
                ny = -0.45f;
            } else if (borderY == (size / 4U) - 1) {
                ny = 0.45f;
            }
            const forge::math::Vec3 n = glm::normalize(forge::math::Vec3(nx, ny, 1.0f));
            normal.rgbaPixels[idx + 0] = static_cast<std::uint8_t>((n.x * 0.5f + 0.5f) * 255.0f);
            normal.rgbaPixels[idx + 1] = static_cast<std::uint8_t>((n.y * 0.5f + 0.5f) * 255.0f);
            normal.rgbaPixels[idx + 2] = static_cast<std::uint8_t>((n.z * 0.5f + 0.5f) * 255.0f);
            normal.rgbaPixels[idx + 3] = 255U;

            // glTF Metallic-Roughness: G = roughness, B = metallic
            const std::uint8_t rough = seam ? 230U : (dark ? 110U : 165U);
            mr.rgbaPixels[idx + 0] = 255U;
            mr.rgbaPixels[idx + 1] = rough;
            mr.rgbaPixels[idx + 2] = 15U;
            mr.rgbaPixels[idx + 3] = 255U;

            const std::uint8_t aoVal = seam ? 110U : 255U;
            ao.rgbaPixels[idx + 0] = aoVal;
            ao.rgbaPixels[idx + 1] = aoVal;
            ao.rgbaPixels[idx + 2] = aoVal;
            ao.rgbaPixels[idx + 3] = 255U;
        }
    }

    mat.albedoTex = std::move(albedo);
    mat.normalTex = std::move(normal);
    mat.metallicRoughnessTex = std::move(mr);
    mat.aoTex = std::move(ao);
    mat.metallic = 1.0f;
    mat.roughness = 1.0f;
    return mat;
}

PbrMaterialAsset CreateProceduralMetalPlateMaterial(std::uint32_t size) {
    PbrMaterialAsset mat;
    TextureData albedo{size, size, std::vector<std::uint8_t>(size * size * 4U)};
    TextureData normal{size, size, std::vector<std::uint8_t>(size * size * 4U)};
    TextureData mr{size, size, std::vector<std::uint8_t>(size * size * 4U)};
    TextureData ao{size, size, std::vector<std::uint8_t>(size * size * 4U)};
    TextureData emissive{size, size, std::vector<std::uint8_t>(size * size * 4U)};

    for (std::uint32_t y = 0; y < size; ++y) {
        for (std::uint32_t x = 0; x < size; ++x) {
            const std::size_t idx = (static_cast<std::size_t>(y) * size + x) * 4U;
            const float fx = static_cast<float>(x) / static_cast<float>(size);
            const float fy = static_cast<float>(y) / static_cast<float>(size);

            const float brush = std::sin(fx * 90.0f) * 0.04f + std::sin(fy * 12.0f) * 0.03f;
            const bool panelGroove = (x % 64U < 3U) || (y % 64U < 3U);
            const bool glowStripe = (y > size * 3U / 7U && y < size * 4U / 7U) && (x % 64U > 12U && x % 64U < 52U);

            const float c = std::clamp(0.55f + brush - (panelGroove ? 0.35f : 0.0f), 0.05f, 1.0f);
            albedo.rgbaPixels[idx + 0] = static_cast<std::uint8_t>(c * 210.0f);
            albedo.rgbaPixels[idx + 1] = static_cast<std::uint8_t>(c * 215.0f);
            albedo.rgbaPixels[idx + 2] = static_cast<std::uint8_t>(c * 225.0f);
            albedo.rgbaPixels[idx + 3] = 255U;

            const float nx = (x % 64U == 0) ? -0.6f : ((x % 64U == 2) ? 0.6f : brush * 0.25f);
            const float ny = (y % 64U == 0) ? -0.6f : ((y % 64U == 2) ? 0.6f : 0.0f);
            const forge::math::Vec3 n = glm::normalize(forge::math::Vec3(nx, ny, 1.0f));
            normal.rgbaPixels[idx + 0] = static_cast<std::uint8_t>((n.x * 0.5f + 0.5f) * 255.0f);
            normal.rgbaPixels[idx + 1] = static_cast<std::uint8_t>((n.y * 0.5f + 0.5f) * 255.0f);
            normal.rgbaPixels[idx + 2] = static_cast<std::uint8_t>((n.z * 0.5f + 0.5f) * 255.0f);
            normal.rgbaPixels[idx + 3] = 255U;

            const std::uint8_t rough = panelGroove ? 220U : static_cast<std::uint8_t>(70.0f + brush * 200.0f);
            const std::uint8_t metal = panelGroove ? 40U : 235U;
            mr.rgbaPixels[idx + 0] = 255U;
            mr.rgbaPixels[idx + 1] = rough;
            mr.rgbaPixels[idx + 2] = metal;
            mr.rgbaPixels[idx + 3] = 255U;

            const std::uint8_t aoVal = panelGroove ? 100U : 255U;
            ao.rgbaPixels[idx + 0] = aoVal;
            ao.rgbaPixels[idx + 1] = aoVal;
            ao.rgbaPixels[idx + 2] = aoVal;
            ao.rgbaPixels[idx + 3] = 255U;

            emissive.rgbaPixels[idx + 0] = glowStripe ? 25U : 0U;
            emissive.rgbaPixels[idx + 1] = glowStripe ? 180U : 0U;
            emissive.rgbaPixels[idx + 2] = glowStripe ? 255U : 0U;
            emissive.rgbaPixels[idx + 3] = 255U;
        }
    }

    mat.albedoTex = std::move(albedo);
    mat.normalTex = std::move(normal);
    mat.metallicRoughnessTex = std::move(mr);
    mat.aoTex = std::move(ao);
    mat.emissiveTex = std::move(emissive);
    mat.emissiveColor = {1.5f, 1.5f, 1.5f};
    mat.metallic = 1.0f;
    mat.roughness = 1.0f;
    return mat;
}

TextureData CreateParticleAtlasTexture(std::uint32_t size) {
    // 2x2 atlas: (0,0) soft radial glow, (1,0) fiery wisp, (0,1) star spark, (1,1) smoke puff
    TextureData tex{size, size, std::vector<std::uint8_t>(size * size * 4U, 0)};
    const float half = static_cast<float>(size) * 0.5f;

    for (std::uint32_t y = 0; y < size; ++y) {
        for (std::uint32_t x = 0; x < size; ++x) {
            const std::uint32_t cellX = (x >= size / 2U) ? 1U : 0U;
            const std::uint32_t cellY = (y >= size / 2U) ? 1U : 0U;
            const float lx = (static_cast<float>(x % (size / 2U)) / half) * 2.0f - 1.0f;
            const float ly = (static_cast<float>(y % (size / 2U)) / half) * 2.0f - 1.0f;
            const float r = std::sqrt(lx * lx + ly * ly);
            const float falloff = std::clamp(1.0f - r, 0.0f, 1.0f);
            float alpha = falloff * falloff;

            if (cellX == 1 && cellY == 0) {
                // Flame wisp
                const float angle = std::atan2(ly, lx);
                const float wisp = 0.8f + 0.2f * std::sin(angle * 5.0f + r * 6.0f);
                alpha = std::clamp(falloff * falloff * wisp, 0.0f, 1.0f);
            } else if (cellX == 0 && cellY == 1) {
                // Star spark
                const float cross = std::exp(-std::abs(lx) * 8.0f) * std::exp(-std::abs(ly) * 2.0f) +
                                    std::exp(-std::abs(ly) * 8.0f) * std::exp(-std::abs(lx) * 2.0f);
                alpha = std::clamp(cross * falloff + falloff * falloff * 0.4f, 0.0f, 1.0f);
            } else if (cellX == 1 && cellY == 1) {
                // Soft smoke cloud
                const float angle = std::atan2(ly, lx);
                const float cloud = 0.72f + 0.28f * std::sin(angle * 3.0f + lx * 4.0f) *
                                                 std::cos(ly * 4.0f);
                alpha = std::clamp(std::pow(falloff, 1.3f) * cloud * 0.85f, 0.0f, 1.0f);
            }

            const std::size_t idx = (static_cast<std::size_t>(y) * size + x) * 4U;
            tex.rgbaPixels[idx + 0] = 255U;
            tex.rgbaPixels[idx + 1] = 255U;
            tex.rgbaPixels[idx + 2] = 255U;
            tex.rgbaPixels[idx + 3] = static_cast<std::uint8_t>(alpha * 255.0f);
        }
    }
    return tex;
}

namespace {

float SrgbToLinear(float c) {
    return c <= 0.04045f ? (c / 12.92f) : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

float LinearToSrgb(float c) {
    const float clamped = std::clamp(c, 0.0f, 1.0f);
    return clamped <= 0.0031308f ? (clamped * 12.92f)
                                 : (1.055f * std::pow(clamped, 1.0f / 2.4f) - 0.055f);
}

} // namespace

PaddedTileUv ComputePaddedTileUv(std::uint32_t col,
                                 std::uint32_t row,
                                 std::uint32_t cols,
                                 std::uint32_t rows,
                                 std::uint32_t tileSizePx,
                                 std::uint32_t paddingPx) {
    const std::uint32_t pad = std::max(2U, paddingPx);
    const std::uint32_t safeCols = std::max(1U, cols);
    const std::uint32_t safeRows = std::max(1U, rows);
    const std::uint32_t safeTile = std::max(2U, tileSizePx);
    const float cellW = static_cast<float>(safeTile + 2U * pad);
    const float cellH = static_cast<float>(safeTile + 2U * pad);
    const float totalW = static_cast<float>(safeCols) * cellW;
    const float totalH = static_cast<float>(safeRows) * cellH;
    const float xBase = static_cast<float>(col) * cellW + static_cast<float>(pad);
    const float yBase = static_cast<float>(row) * cellH + static_cast<float>(pad);
    return PaddedTileUv{
        (xBase + 0.5f) / totalW,
        (yBase + 0.5f) / totalH,
        (xBase + static_cast<float>(safeTile) - 0.5f) / totalW,
        (yBase + static_cast<float>(safeTile) - 0.5f) / totalH,
    };
}

TextureData PackPaddedTileAtlas(std::span<const TextureData> tiles,
                                std::uint32_t cols,
                                std::uint32_t rows,
                                std::uint32_t paddingPx) {
    const std::uint32_t pad = std::max(2U, paddingPx);
    const std::uint32_t safeCols = std::max(1U, cols);
    const std::uint32_t safeRows = std::max(1U, rows);
    std::uint32_t tileSize = 16U;
    for (const auto& t : tiles) {
        if (t.width > 0U && t.height > 0U) {
            tileSize = std::max(tileSize, std::max(t.width, t.height));
            break;
        }
    }
    const std::uint32_t cell = tileSize + 2U * pad;
    const std::uint32_t atlasW = safeCols * cell;
    const std::uint32_t atlasH = safeRows * cell;
    TextureData out{atlasW, atlasH, std::vector<std::uint8_t>(static_cast<std::size_t>(atlasW) * atlasH * 4ULL, 0U)};

    for (std::uint32_t r = 0; r < safeRows; ++r) {
        for (std::uint32_t c = 0; c < safeCols; ++c) {
            const std::size_t tidx = static_cast<std::size_t>(r) * safeCols + c;
            if (tidx >= tiles.size() || tiles[tidx].width == 0U || tiles[tidx].height == 0U ||
                tiles[tidx].rgbaPixels.size() <
                    static_cast<std::size_t>(tiles[tidx].width) * tiles[tidx].height * 4ULL) {
                continue;
            }
            const auto& src = tiles[tidx];
            const std::uint32_t originX = c * cell;
            const std::uint32_t originY = r * cell;
            for (std::uint32_t dy = 0; dy < cell; ++dy) {
                // Clamp gutter pixels cleanly to nearest tile edge pixel
                const std::uint32_t ly =
                    (dy < pad) ? 0U : ((dy >= pad + tileSize) ? (tileSize - 1U) : (dy - pad));
                const std::uint32_t sy = std::min(src.height - 1U, (ly * src.height) / tileSize);
                for (std::uint32_t dx = 0; dx < cell; ++dx) {
                    const std::uint32_t lx =
                        (dx < pad) ? 0U : ((dx >= pad + tileSize) ? (tileSize - 1U) : (dx - pad));
                    const std::uint32_t sx = std::min(src.width - 1U, (lx * src.width) / tileSize);
                    const std::size_t sIdx = (static_cast<std::size_t>(sy) * src.width + sx) * 4ULL;
                    const std::size_t dIdx =
                        (static_cast<std::size_t>(originY + dy) * atlasW + (originX + dx)) * 4ULL;
                    out.rgbaPixels[dIdx + 0] = src.rgbaPixels[sIdx + 0];
                    out.rgbaPixels[dIdx + 1] = src.rgbaPixels[sIdx + 1];
                    out.rgbaPixels[dIdx + 2] = src.rgbaPixels[sIdx + 2];
                    out.rgbaPixels[dIdx + 3] = src.rgbaPixels[sIdx + 3];
                }
            }
        }
    }
    return out;
}

std::vector<TextureData> GenerateMipChain(const TextureData& baseLevel,
                                          bool srgbColor,
                                          bool renormalizeNormal) {
    std::vector<TextureData> chain;
    if (baseLevel.width == 0U || baseLevel.height == 0U || baseLevel.rgbaPixels.empty()) {
        return chain;
    }
    chain.push_back(baseLevel);
    while (chain.back().width > 1U || chain.back().height > 1U) {
        const auto& prev = chain.back();
        const std::uint32_t nw = std::max(1U, prev.width / 2U);
        const std::uint32_t nh = std::max(1U, prev.height / 2U);
        TextureData next{nw, nh, std::vector<std::uint8_t>(static_cast<std::size_t>(nw) * nh * 4ULL, 255U)};

        for (std::uint32_t y = 0; y < nh; ++y) {
            const std::uint32_t y0 = std::min(prev.height - 1U, y * 2U);
            const std::uint32_t y1 = std::min(prev.height - 1U, y * 2U + 1U);
            for (std::uint32_t x = 0; x < nw; ++x) {
                const std::uint32_t x0 = std::min(prev.width - 1U, x * 2U);
                const std::uint32_t x1 = std::min(prev.width - 1U, x * 2U + 1U);
                const std::uint32_t coords[4][2] = {{x0, y0}, {x1, y0}, {x0, y1}, {x1, y1}};

                float sum[4]{0.0f, 0.0f, 0.0f, 0.0f};
                for (const auto& pt : coords) {
                    const std::size_t idx =
                        (static_cast<std::size_t>(pt[1]) * prev.width + pt[0]) * 4ULL;
                    for (std::size_t ch = 0; ch < 3U; ++ch) {
                        const float v = static_cast<float>(prev.rgbaPixels[idx + ch]) / 255.0f;
                        if (renormalizeNormal) {
                            sum[ch] += v * 2.0f - 1.0f;
                        } else if (srgbColor) {
                            sum[ch] += SrgbToLinear(v);
                        } else {
                            sum[ch] += v;
                        }
                    }
                    sum[3] += static_cast<float>(prev.rgbaPixels[idx + 3]) / 255.0f;
                }

                const std::size_t outIdx = (static_cast<std::size_t>(y) * nw + x) * 4ULL;
                if (renormalizeNormal) {
                    forge::math::Vec3 n(sum[0] * 0.25f, sum[1] * 0.25f, sum[2] * 0.25f);
                    const float len = glm::length(n);
                    n = (len > 1e-4f) ? (n / len) : forge::math::Vec3(0.0f, 0.0f, 1.0f);
                    next.rgbaPixels[outIdx + 0] =
                        static_cast<std::uint8_t>(std::clamp(n.x * 0.5f + 0.5f, 0.0f, 1.0f) * 255.0f);
                    next.rgbaPixels[outIdx + 1] =
                        static_cast<std::uint8_t>(std::clamp(n.y * 0.5f + 0.5f, 0.0f, 1.0f) * 255.0f);
                    next.rgbaPixels[outIdx + 2] =
                        static_cast<std::uint8_t>(std::clamp(n.z * 0.5f + 0.5f, 0.0f, 1.0f) * 255.0f);
                } else {
                    for (std::size_t ch = 0; ch < 3U; ++ch) {
                        const float avg = sum[ch] * 0.25f;
                        const float out = srgbColor ? LinearToSrgb(avg) : avg;
                        next.rgbaPixels[outIdx + ch] =
                            static_cast<std::uint8_t>(std::clamp(out, 0.0f, 1.0f) * 255.0f);
                    }
                }
                next.rgbaPixels[outIdx + 3] =
                    static_cast<std::uint8_t>(std::clamp(sum[3] * 0.25f, 0.0f, 1.0f) * 255.0f);
            }
        }
        chain.push_back(std::move(next));
    }
    return chain;
}

} // namespace forge::assets
