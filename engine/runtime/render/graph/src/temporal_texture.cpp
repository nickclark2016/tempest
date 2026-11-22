#include <tempest/render_graph/temporal_texture.hpp>

namespace tempest::render_graph
{
    temporal_texture::temporal_texture(rhi::device& dev, const temporal_texture_desc& desc, uint32_t surface_width,
                                       uint32_t surface_height, uint32_t min_slots)
    {
        _init(dev, desc, surface_width, surface_height, min_slots);
    }

    auto temporal_texture::on_resize(rhi::device& dev, uint32_t surface_width, uint32_t surface_height)
        -> temporal_resources
    {
        if (_desc.desc.size.mode == size_mode::surface_relative)
        {
            auto old_resources = extract_resources();
            _init(dev, _desc, surface_width, surface_height, _min_slots);
            return old_resources;
        }
        return temporal_resources{};
    }

    auto temporal_texture::release(rhi::device& dev) -> void
    {
        for (const auto& sampled_desc : _sampled_descriptors)
        {
            if (sampled_desc.index != ~0U)
            {
                dev.free_descriptor(rhi::descriptor_type::sampled_image, sampled_desc);
            }
        }
        _sampled_descriptors.clear();

        for (const auto& mip_sampled_desc : _mip_sampled_descriptors)
        {
            if (mip_sampled_desc.index != ~0U)
            {
                dev.free_descriptor(rhi::descriptor_type::sampled_image, mip_sampled_desc);
            }
        }
        _mip_sampled_descriptors.clear();

        for (const auto& mip_storage_desc : _mip_storage_descriptors)
        {
            if (mip_storage_desc.index != ~0U)
            {
                dev.free_descriptor(rhi::descriptor_type::storage_image, mip_storage_desc);
            }
        }
        _mip_storage_descriptors.clear();

        for (const auto& mip_view : _mip_views)
        {
            if (mip_view.handle != 0)
            {
                dev.destroy_texture_view(mip_view);
            }
        }
        _mip_views.clear();

        for (size_t i = 0; i < _views.size(); ++i)
        {
            dev.destroy_texture_view(_views[i]);
            dev.destroy_texture(_textures[i]);
        }
        _views.clear();
        _textures.clear();
        _current_slot = 0;
        _valid_history_frames = 0;
        _mip_count = 0;
    }

    auto temporal_texture::_init(rhi::device& dev, const temporal_texture_desc& desc, uint32_t surface_width,
                                 uint32_t surface_height, uint32_t min_slots) -> bool
    {
        release(dev);

        _desc = desc;
        _current_slot = 0;
        _valid_history_frames = 0;
        _min_slots = tempest::max(min_slots, 2U);

        const auto res_size = _desc.desc.size.evaluate(surface_width, surface_height);

        auto usage = _desc.desc.usage;
        if (usage == rhi::texture_usage::none)
        {
            usage = rhi::texture_usage::sampled | rhi::texture_usage::storage | rhi::texture_usage::color_attachment;
        }

        const auto mip_count = tempest::max(_desc.desc.mip_levels, 1U);
        _mip_count = mip_count;

        const auto req_desc = rhi::texture_desc{
            .width = res_size.width,
            .height = res_size.height,
            .depth = res_size.depth,
            .mip_levels = mip_count,
            .array_layers = _desc.desc.array_layers,
            .format = _desc.desc.format,
            .memory_usage = _desc.desc.memory_usage,
            .usage = usage,
            .name = _desc.desc.name,
        };

        const auto total_slots =
            tempest::min(tempest::max(_desc.history_count + 1U, _min_slots), static_cast<uint32_t>(max_temporal_slots));

        const auto allocate_sampled = static_cast<bool>(req_desc.usage & rhi::texture_usage::sampled);
        const auto allocate_storage = static_cast<bool>(req_desc.usage & rhi::texture_usage::storage);

        for (uint32_t i = 0; i < total_slots; ++i)
        {
            const auto tex = dev.create_texture(req_desc);
            const auto view = dev.create_texture_view(tex, rhi::texture_view_desc{
                                                               .override_format = nullopt,
                                                               .base_mip_level = 0,
                                                               .mip_level_count = req_desc.mip_levels,
                                                               .base_array_layer = 0,
                                                               .array_layer_count = req_desc.array_layers,
                                                           });
            _textures.push_back(tex);
            _views.push_back(view);

            if (allocate_sampled)
            {
                const auto sampled_desc = dev.allocate_descriptor(rhi::descriptor_type::sampled_image);
                dev.write_sampled_image_descriptor(sampled_desc, view, rhi::image_layout::general);
                _sampled_descriptors.push_back(sampled_desc);
            }

            for (uint32_t mip = 0; mip < mip_count; ++mip)
            {
                auto target_mip_view = view;
                if (mip_count > 1)
                {
                    target_mip_view = dev.create_texture_view(tex, rhi::texture_view_desc{
                                                                       .override_format = nullopt,
                                                                       .base_mip_level = mip,
                                                                       .mip_level_count = 1,
                                                                       .base_array_layer = 0,
                                                                       .array_layer_count = req_desc.array_layers,
                                                                   });
                    _mip_views.push_back(target_mip_view);

                    if (allocate_sampled)
                    {
                        const auto mip_sampled_desc = dev.allocate_descriptor(rhi::descriptor_type::sampled_image);
                        dev.write_sampled_image_descriptor(mip_sampled_desc, target_mip_view,
                                                           rhi::image_layout::general);
                        _mip_sampled_descriptors.push_back(mip_sampled_desc);
                    }
                }

                if (allocate_storage)
                {
                    const auto mip_storage_desc = dev.allocate_descriptor(rhi::descriptor_type::storage_image);
                    dev.write_storage_image_descriptor(mip_storage_desc, target_mip_view, rhi::image_layout::general);
                    _mip_storage_descriptors.push_back(mip_storage_desc);
                }
            }
        }

        return !_textures.empty();
    }
} // namespace tempest::render_graph
