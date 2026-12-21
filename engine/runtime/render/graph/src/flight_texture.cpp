#include <tempest/render_graph/flight_texture.hpp>

namespace tempest::render_graph
{
    auto flight_texture::create(rhi::device& dev, const flight_texture_desc& desc, uint32_t surface_width,
                                uint32_t surface_height)
        -> expected<unique_ptr<flight_texture>, rhi::resource_creation_error>
    {
        auto instance = unique_ptr<flight_texture>{new flight_texture{}};
        const auto init_res = instance->_init(dev, desc, surface_width, surface_height);
        if (!init_res.has_value()) [[unlikely]]
        {
            instance->release(dev);
            return unexpected(init_res.error());
        }
        return instance;
    }

    auto flight_texture::on_resize(rhi::device& dev, uint32_t surface_width, uint32_t surface_height) -> void
    {
        if (_desc.desc.size.mode == size_mode::surface_relative)
        {
            [[maybe_unused]] const auto init_res = _init(dev, _desc, surface_width, surface_height);
        }
    }

    auto flight_texture::release(rhi::device& dev) -> void
    {
        for (auto& _sampled_descriptor : _sampled_descriptors)
        {
            if (_sampled_descriptor.index != ~0U)
            {
                dev.free_descriptor(rhi::descriptor_type::sampled_image, _sampled_descriptor);
            }
        }
        _sampled_descriptors.clear();

        for (size_t tex_idx = 0; tex_idx < _views.size(); ++tex_idx)
        {
            dev.destroy_texture_view(_views[tex_idx]);
            dev.destroy_texture(_textures[tex_idx]);
        }
        _views.clear();
        _textures.clear();
    }

    auto flight_texture::_init(rhi::device& dev, const flight_texture_desc& desc, uint32_t surface_width,
                               uint32_t surface_height) -> expected<void, rhi::resource_creation_error>
    {
        release(dev);

        _desc = desc;

        const auto res_size = _desc.desc.size.evaluate(surface_width, surface_height);

        auto usage = _desc.desc.usage;
        if (usage == rhi::texture_usage::none)
        {
            usage = rhi::texture_usage::sampled | rhi::texture_usage::storage | rhi::texture_usage::color_attachment;
        }

        const auto req_desc = rhi::texture_desc{
            .width = res_size.width,
            .height = res_size.height,
            .depth = res_size.depth,
            .mip_levels = _desc.desc.mip_levels,
            .array_layers = _desc.desc.array_layers,
            .format = _desc.desc.format,
            .memory_usage = _desc.desc.memory_usage,
            .usage = usage,
            .name = _desc.desc.name,
        };

        const auto total_slots =
            tempest::min(tempest::max(_desc.flight_slots, 1U), static_cast<uint32_t>(max_flight_slots));

        const auto allocate_sampled = static_cast<bool>(req_desc.usage & rhi::texture_usage::sampled);

        for (uint32_t slot_idx = 0; slot_idx < total_slots; ++slot_idx)
        {
            const auto tex_res = dev.create_texture(req_desc);
            if (!tex_res.has_value()) [[unlikely]]
            {
                return unexpected(tex_res.error());
            }
            const auto tex = *tex_res;
            const auto view_res = dev.create_texture_view(tex, rhi::texture_view_desc{
                                                                   .override_format = nullopt,
                                                                   .base_mip_level = 0,
                                                                   .mip_level_count = req_desc.mip_levels,
                                                                   .base_array_layer = 0,
                                                                   .array_layer_count = req_desc.array_layers,
                                                               });
            if (!view_res.has_value()) [[unlikely]]
            {
                dev.destroy_texture(tex);
                return unexpected(view_res.error());
            }
            const auto view = *view_res;
            _textures.push_back(tex);
            _views.push_back(view);

            if (allocate_sampled)
            {
                const auto sampled_desc_res = dev.allocate_descriptor(rhi::descriptor_type::sampled_image);
                if (!sampled_desc_res.has_value()) [[unlikely]]
                {
                    return unexpected(rhi::resource_creation_error::out_of_memory);
                }
                const auto sampled_desc = *sampled_desc_res;
                dev.write_sampled_image_descriptor(sampled_desc, view, rhi::image_layout::general);
                _sampled_descriptors.push_back(sampled_desc);
            }
        }

        if (_textures.empty())
        {
            return unexpected(rhi::resource_creation_error::creation_failed);
        }
        return {};
    }
} // namespace tempest::render_graph
