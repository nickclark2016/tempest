#include <tempest/assert.hpp>
#include <tempest/render_graph/context.hpp>
#include <tempest/render_graph/flight_texture.hpp>
#include <tempest/render_graph/pass_builder.hpp>
#include <tempest/render_graph/render_graph.hpp>
#include <tempest/render_graph/temporal_texture.hpp>

namespace tempest::render_graph
{
    // =========================================================================
    // pass_execution_context
    // =========================================================================

    auto pass_execution_context::get_texture(rg_texture_id tex) const
        -> expected<rhi::texture_handle, resource_lookup_error>
    {
        if (_graph == nullptr)
        {
            return unexpected(resource_lookup_error::unallocated);
        }
        if (!tex.is_valid())
        {
            return unexpected(resource_lookup_error::invalid_id);
        }
        const auto alloc_res = _graph->get_physical_texture(tex.id);
        if (!alloc_res.has_value()) [[unlikely]]
        {
            return unexpected(alloc_res.error());
        }
        return alloc_res->handle;
    }

    auto pass_execution_context::get_texture_view(rg_texture_id tex) const
        -> expected<rhi::texture_view_handle, resource_lookup_error>
    {
        if (_graph == nullptr)
        {
            return unexpected(resource_lookup_error::unallocated);
        }
        if (!tex.is_valid())
        {
            return unexpected(resource_lookup_error::invalid_id);
        }
        const auto alloc_res = _graph->get_physical_texture(tex.id);
        if (!alloc_res.has_value()) [[unlikely]]
        {
            return unexpected(alloc_res.error());
        }
        return alloc_res->default_view;
    }

    auto pass_execution_context::get_buffer(rg_buffer_id buf) const
        -> expected<rhi::buffer_handle, resource_lookup_error>
    {
        if (_graph == nullptr)
        {
            return unexpected(resource_lookup_error::unallocated);
        }
        if (!buf.is_valid())
        {
            return unexpected(resource_lookup_error::invalid_id);
        }
        const auto alloc_res = _graph->get_physical_buffer(buf.id);
        if (!alloc_res.has_value()) [[unlikely]]
        {
            return unexpected(alloc_res.error());
        }
        return alloc_res->handle;
    }

    auto pass_execution_context::get_buffer_device_address(rg_buffer_id buf) const
        -> expected<uint64_t, resource_lookup_error>
    {
        if (_graph == nullptr)
        {
            return unexpected(resource_lookup_error::unallocated);
        }
        if (!buf.is_valid())
        {
            return unexpected(resource_lookup_error::invalid_id);
        }
        const auto alloc_res = _graph->get_physical_buffer(buf.id);
        if (!alloc_res.has_value()) [[unlikely]]
        {
            return unexpected(alloc_res.error());
        }
        return alloc_res->device_address;
    }

    auto pass_execution_context::get_texture_descriptor(rg_texture_id tex) const
        -> expected<uint32_t, resource_lookup_error>
    {
        if (_graph == nullptr)
        {
            return unexpected(resource_lookup_error::unallocated);
        }
        if (!tex.is_valid())
        {
            return unexpected(resource_lookup_error::invalid_id);
        }
        const auto alloc_res = _graph->get_physical_texture(tex.id);
        if (!alloc_res.has_value()) [[unlikely]]
        {
            return unexpected(alloc_res.error());
        }
        return alloc_res->sampled_descriptor.index;
    }

    auto pass_execution_context::get_texture_mip_descriptor(rg_texture_id tex, uint32_t mip) const
        -> expected<uint32_t, resource_lookup_error>
    {
        if (_graph == nullptr)
        {
            return unexpected(resource_lookup_error::unallocated);
        }
        if (!tex.is_valid())
        {
            return unexpected(resource_lookup_error::invalid_id);
        }
        const auto alloc_res = _graph->get_physical_texture(tex.id);
        if (!alloc_res.has_value()) [[unlikely]]
        {
            return unexpected(alloc_res.error());
        }
        const auto& alloc = *alloc_res;
        if (mip < alloc.mip_sampled_descriptors.size())
        {
            return alloc.mip_sampled_descriptors[mip].index;
        }
        if (mip == 0 && alloc.mip_sampled_descriptors.empty())
        {
            return alloc.sampled_descriptor.index;
        }
        return unexpected(resource_lookup_error::invalid_mip);
    }

    auto pass_execution_context::get_storage_texture_descriptor(rg_texture_id tex) const
        -> expected<uint32_t, resource_lookup_error>
    {
        if (_graph == nullptr)
        {
            return unexpected(resource_lookup_error::unallocated);
        }
        if (!tex.is_valid())
        {
            return unexpected(resource_lookup_error::invalid_id);
        }
        const auto alloc_res = _graph->get_physical_texture(tex.id);
        if (!alloc_res.has_value()) [[unlikely]]
        {
            return unexpected(alloc_res.error());
        }
        return alloc_res->storage_descriptor.index;
    }

    auto pass_execution_context::get_storage_texture_mip_descriptor(rg_texture_id tex, uint32_t mip) const
        -> expected<uint32_t, resource_lookup_error>
    {
        if (_graph == nullptr)
        {
            return unexpected(resource_lookup_error::unallocated);
        }
        if (!tex.is_valid())
        {
            return unexpected(resource_lookup_error::invalid_id);
        }
        const auto alloc_res = _graph->get_physical_texture(tex.id);
        if (!alloc_res.has_value()) [[unlikely]]
        {
            return unexpected(alloc_res.error());
        }
        const auto& alloc = *alloc_res;
        if (mip < alloc.mip_storage_descriptors.size())
        {
            return alloc.mip_storage_descriptors[mip].index;
        }
        if (mip == 0 && alloc.mip_storage_descriptors.empty())
        {
            return alloc.storage_descriptor.index;
        }
        return unexpected(resource_lookup_error::invalid_mip);
    }

    auto pass_execution_context::get_resolved_size(rg_texture_id tex) const
        -> expected<resolved_size, resource_lookup_error>
    {
        if (_graph == nullptr)
        {
            return unexpected(resource_lookup_error::unallocated);
        }
        return _graph->resolve_texture_size(tex);
    }

    // =========================================================================
    // pass_builder
    // =========================================================================

    auto pass_builder::create_texture(const rg_texture_desc& desc) -> rg_texture_id
    {
        const auto id = _graph->create_texture(desc);
        _node->texture_outputs.push_back(id);
        return id;
    }

    auto pass_builder::create_buffer(const rg_buffer_desc& desc) -> rg_buffer_id
    {
        const auto id = _graph->create_buffer(desc);
        _node->buffer_outputs.push_back(id);
        return id;
    }

    auto pass_builder::import_texture(rhi::texture_handle handle, rhi::texture_view_handle view,
                                      rhi::image_layout initial_layout, rhi::descriptor_handle sampled_descriptor,
                                      optional<rg_texture_desc> desc)
        -> rg_texture_id
    {
        return _graph->import_texture(handle, view, initial_layout, sampled_descriptor, desc);
    }

    auto pass_builder::import_texture(rhi::texture_handle handle, rhi::image_layout initial_layout) -> rg_texture_id
    {
        return _graph->import_texture(handle, initial_layout);
    }

    auto pass_builder::import_buffer(rhi::buffer_handle handle) -> rg_buffer_id
    {
        return _graph->import_buffer(handle);
    }

    auto pass_builder::read(rg_texture_id tex, enum_mask<rhi::pipeline_stage> stages,
                            enum_mask<rhi::resource_access> access, rhi::image_layout layout,
                            const rg_subresource_range& subresource) -> rg_texture_id
    {
        _node->texture_accesses.push_back(texture_access{
            .texture = tex,
            .type = access_type::read,
            .stages = stages,
            .access = access,
            .layout = layout,
            .subresource = subresource,
            .load_op = rhi::load_op::dont_care,
            .store_op = rhi::store_op::dont_care,
            .clear_color = {},
            .clear_depth_stencil = {},
            .attachment = attachment_type::none,
        });

        return tex;
    }

    auto pass_builder::write(rg_texture_id tex, enum_mask<rhi::pipeline_stage> stages,
                             enum_mask<rhi::resource_access> access, rhi::image_layout layout,
                             const rg_subresource_range& subresource) -> rg_texture_id
    {
        _node->texture_accesses.push_back(texture_access{
            .texture = tex,
            .type = access_type::write,
            .stages = stages,
            .access = access,
            .layout = layout,
            .subresource = subresource,
            .load_op = rhi::load_op::dont_care,
            .store_op = rhi::store_op::dont_care,
            .clear_color = {},
            .clear_depth_stencil = {},
            .attachment = attachment_type::none,
        });

        const auto next = tex.next_version();
        _node->texture_outputs.push_back(next);
        return next;
    }

    auto pass_builder::read_write(rg_texture_id tex, enum_mask<rhi::pipeline_stage> stages,
                                  enum_mask<rhi::resource_access> access, rhi::image_layout layout,
                                  const rg_subresource_range& subresource) -> rg_texture_id
    {
        read(tex, stages, access, layout, subresource);
        return write(tex, stages, access, layout, subresource);
    }

    auto pass_builder::set_color_attachment([[maybe_unused]] uint32_t slot, const rg_color_attachment& attachment)
        -> rg_texture_id
    {
        _node->texture_accesses.push_back(texture_access{
            .texture = attachment.texture,
            .type = access_type::write,
            .stages = rhi::pipeline_stage::attachment_output,
            .access = (attachment.load_op == rhi::load_op::load) ? rhi::resource_access::read_write
                                                                 : rhi::resource_access::write,
            .layout = rhi::image_layout::general,
            .subresource = attachment.subresource,
            .load_op = attachment.load_op,
            .store_op = attachment.store_op,
            .clear_color = attachment.clear_value,
            .clear_depth_stencil = {},
            .attachment = attachment_type::color,
        });

        const auto next = attachment.texture.next_version();
        _node->texture_outputs.push_back(next);
        return next;
    }

    auto pass_builder::set_depth_stencil_attachment(const rg_depth_stencil_attachment& attachment) -> rg_texture_id
    {
        _node->texture_accesses.push_back(texture_access{
            .texture = attachment.texture,
            .type = access_type::write,
            .stages = rhi::pipeline_stage::early_fragment_tests | rhi::pipeline_stage::late_fragment_tests,
            .access = rhi::resource_access::read_write,
            .layout = rhi::image_layout::general,
            .subresource = attachment.subresource,
            .load_op = attachment.depth_load_op,
            .store_op = attachment.depth_store_op,
            .clear_color = {},
            .clear_depth_stencil = attachment.clear_value,
            .attachment = attachment_type::depth_stencil,
        });

        const auto next = attachment.texture.next_version();
        _node->texture_outputs.push_back(next);
        return next;
    }

    auto pass_builder::use_temporal_texture(temporal_texture& tex, uint32_t requested_history_depth) -> temporal_binding
    {
        _graph->track_temporal_resource(&tex);

        auto binding = temporal_binding{};
        const auto max_history = tempest::min(requested_history_depth, static_cast<uint32_t>(max_history_frames));

        for (uint32_t delta = 1; delta <= max_history; ++delta)
        {
            if (tex.is_history_valid(delta))
            {
                const auto h = tex.get_history_texture(delta);
                const auto v = tex.get_history_view(delta);
                const auto desc = tex.get_history_sampled_descriptor(delta);
                const auto imported_id = import_texture(tempest::unwrap(h), tempest::unwrap(v), rhi::image_layout::general,
                                                        desc.has_value() ? *desc : rhi::descriptor_handle{},
                                                        tex.get_desc().desc);
                binding.history_reads.push_back(imported_id);
            }
        }

        const auto write_h = tex.get_write_texture();
        const auto write_v = tex.get_write_view();
        const auto write_desc = tex.get_write_sampled_descriptor();
        binding.target_write = import_texture(tempest::unwrap(write_h), tempest::unwrap(write_v),
                                              rhi::image_layout::undefined,
                                              write_desc.has_value() ? *write_desc : rhi::descriptor_handle{},
                                              tex.get_desc().desc);

        return binding;
    }

    auto pass_builder::set_temporal_color_attachment(uint32_t slot, const rg_temporal_color_attachment& attachment)
        -> rg_texture_id
    {
        _graph->track_temporal_resource(attachment.texture.get());

        const auto write_h = attachment.texture->get_write_texture();
        const auto write_v = attachment.texture->get_write_attachment_view();
        const auto write_desc = attachment.texture->get_write_sampled_descriptor();
        const auto imported_id = import_texture(tempest::unwrap(write_h), tempest::unwrap(write_v),
                                                rhi::image_layout::undefined,
                                                write_desc.has_value() ? *write_desc : rhi::descriptor_handle{},
                                                attachment.texture->get_desc().desc);

        mark_sink();

        return set_color_attachment(slot, rg_color_attachment{
                                              .texture = imported_id,
                                              .load_op = attachment.load_op,
                                              .store_op = attachment.store_op,
                                              .clear_value = attachment.clear_value,
                                              .subresource = attachment.subresource,
                                          });
    }

    auto pass_builder::set_temporal_depth_stencil_attachment(const rg_temporal_depth_stencil_attachment& attachment)
        -> rg_texture_id
    {
        _graph->track_temporal_resource(attachment.texture.get());

        const auto write_h = attachment.texture->get_write_texture();
        const auto write_v = attachment.texture->get_write_attachment_view();
        const auto write_desc = attachment.texture->get_write_sampled_descriptor();
        const auto imported_id = import_texture(tempest::unwrap(write_h), tempest::unwrap(write_v),
                                                rhi::image_layout::undefined,
                                                write_desc.has_value() ? *write_desc : rhi::descriptor_handle{},
                                                attachment.texture->get_desc().desc);

        mark_sink();

        return set_depth_stencil_attachment(rg_depth_stencil_attachment{
            .texture = imported_id,
            .depth_load_op = attachment.depth_load_op,
            .depth_store_op = attachment.depth_store_op,
            .stencil_load_op = attachment.stencil_load_op,
            .stencil_store_op = attachment.stencil_store_op,
            .clear_value = attachment.clear_value,
            .subresource = attachment.subresource,
        });
    }

    void pass_builder::clear_temporal_texture(temporal_texture& tex, rhi::clear_color_value clear_value)
    {
        _graph->add_clear_temporal_pass(tex, clear_value);
    }

    auto pass_builder::set_flight_color_attachment(uint32_t slot, const rg_flight_color_attachment& attachment)
        -> rg_texture_id
    {
        const auto tex_h = attachment.texture->get_texture(attachment.flight_slot);
        const auto view_h = attachment.texture->get_view(attachment.flight_slot);
        const auto desc_h = attachment.texture->get_sampled_descriptor(attachment.flight_slot);
        const auto imported_id = import_texture(tempest::unwrap(tex_h), tempest::unwrap(view_h),
                                                rhi::image_layout::undefined,
                                                desc_h.has_value() ? *desc_h : rhi::descriptor_handle{},
                                                attachment.texture->get_desc().desc);

        mark_sink();

        return set_color_attachment(slot, rg_color_attachment{
                                              .texture = imported_id,
                                              .load_op = attachment.load_op,
                                              .store_op = attachment.store_op,
                                              .clear_value = attachment.clear_value,
                                              .subresource = attachment.subresource,
                                          });
    }

    auto pass_builder::set_flight_depth_stencil_attachment(const rg_flight_depth_stencil_attachment& attachment)
        -> rg_texture_id
    {
        const auto tex_h = attachment.texture->get_texture(attachment.flight_slot);
        const auto view_h = attachment.texture->get_view(attachment.flight_slot);
        const auto desc_h = attachment.texture->get_sampled_descriptor(attachment.flight_slot);
        const auto imported_id = import_texture(tempest::unwrap(tex_h), tempest::unwrap(view_h),
                                                rhi::image_layout::undefined,
                                                desc_h.has_value() ? *desc_h : rhi::descriptor_handle{},
                                                attachment.texture->get_desc().desc);

        mark_sink();

        return set_depth_stencil_attachment(rg_depth_stencil_attachment{
            .texture = imported_id,
            .depth_load_op = attachment.depth_load_op,
            .depth_store_op = attachment.depth_store_op,
            .stencil_load_op = attachment.stencil_load_op,
            .stencil_store_op = attachment.stencil_store_op,
            .clear_value = attachment.clear_value,
            .subresource = attachment.subresource,
        });
    }

    auto pass_builder::read(rg_buffer_id buf, enum_mask<rhi::pipeline_stage> stages,
                            enum_mask<rhi::resource_access> access, uint64_t offset, uint64_t size) -> rg_buffer_id
    {
        _node->buffer_accesses.push_back(buffer_access{
            .buffer = buf,
            .type = access_type::read,
            .stages = stages,
            .access = access,
            .offset = offset,
            .size = size,
        });

        return buf;
    }

    auto pass_builder::write(rg_buffer_id buf, enum_mask<rhi::pipeline_stage> stages,
                             enum_mask<rhi::resource_access> access, uint64_t offset, uint64_t size) -> rg_buffer_id
    {
        _node->buffer_accesses.push_back(buffer_access{
            .buffer = buf,
            .type = access_type::write,
            .stages = stages,
            .access = access,
            .offset = offset,
            .size = size,
        });

        const auto next = buf.next_version();
        _node->buffer_outputs.push_back(next);
        return next;
    }

    auto pass_builder::read_write(rg_buffer_id buf, enum_mask<rhi::pipeline_stage> stages,
                                  enum_mask<rhi::resource_access> access, uint64_t offset, uint64_t size)
        -> rg_buffer_id
    {
        read(buf, stages, access, offset, size);
        return write(buf, stages, access, offset, size);
    }

    void pass_builder::fallback(rg_texture_id produced, rg_texture_id fallback_source)
    {
        _node->texture_fallbacks[produced] = fallback_source;
    }

    void pass_builder::fallback(rg_buffer_id produced, rg_buffer_id fallback_source)
    {
        _node->buffer_fallbacks[produced] = fallback_source;
    }

    auto pass_builder::passthrough(rg_texture_id input) -> rg_texture_id
    {
        const auto next = input.next_version();
        _node->texture_fallbacks[next] = input;
        return next;
    }

    auto pass_builder::passthrough(rg_buffer_id input) -> rg_buffer_id
    {
        const auto next = input.next_version();
        _node->buffer_fallbacks[next] = input;
        return next;
    }

    void pass_builder::mark_sink() noexcept
    {
        _node->is_sink = true;
    }

    void pass_builder::set_execution_queue(queue_type queue) noexcept
    {
        _node->queue = queue;
    }

    void pass_builder::set_enable_condition(function<bool()> condition)
    {
        _node->enable_condition = tempest::move(condition);
    }

    auto pass_builder::enable_pipeline_statistics(enum_mask<rhi::pipeline_statistic_flags> stats) -> pass_builder&
    {
        _node->pipeline_statistics = stats;
        return *this;
    }

    // =========================================================================
    // render_graph
    // =========================================================================

    render_graph::render_graph(uint32_t surface_width, uint32_t surface_height) noexcept
        : _surface_width{surface_width}, _surface_height{surface_height}
    {
    }

    render_graph::render_graph([[maybe_unused]] job::job_system& jobs, uint32_t surface_width,
                               uint32_t surface_height) noexcept
        : render_graph(surface_width, surface_height)
    {
    }

    void render_graph::set_surface_size(uint32_t width, uint32_t height) noexcept
    {
        _surface_width = width;
        _surface_height = height;
    }

    auto render_graph::get_surface_width() const noexcept -> uint32_t
    {
        return _surface_width;
    }

    auto render_graph::get_surface_height() const noexcept -> uint32_t
    {
        return _surface_height;
    }

    auto render_graph::create_texture(const rg_texture_desc& desc) -> rg_texture_id
    {
        return _compiler.register_texture(desc);
    }

    auto render_graph::create_buffer(const rg_buffer_desc& desc) -> rg_buffer_id
    {
        return _compiler.register_buffer(desc);
    }

    auto render_graph::import_texture(rhi::texture_handle handle, rhi::texture_view_handle view,
                                      rhi::image_layout initial_layout, rhi::descriptor_handle sampled_descriptor,
                                      optional<rg_texture_desc> desc, rhi::texture_view_handle attachment_view)
        -> rg_texture_id
    {
        return _compiler.import_texture(handle, view, initial_layout, sampled_descriptor, desc, attachment_view);
    }

    auto render_graph::import_texture(rhi::texture_handle handle, rhi::image_layout initial_layout) -> rg_texture_id
    {
        return _compiler.import_texture(handle, initial_layout);
    }

    auto render_graph::import_buffer(rhi::buffer_handle handle) -> rg_buffer_id
    {
        return _compiler.import_buffer(handle);
    }

    auto render_graph::resolve_texture_size(rg_texture_id tex) const
        -> expected<resolved_size, resource_lookup_error>
    {
        if (!tex.is_valid())
        {
            return unexpected(resource_lookup_error::invalid_id);
        }
        const auto textures = _compiler.get_registered_textures();
        if (tex.id < textures.size())
        {
            return textures[tex.id].desc.size.evaluate(_surface_width, _surface_height);
        }
        return unexpected(resource_lookup_error::not_found);
    }

    struct present_pass_data
    {
        rg_texture_id src;
        rg_texture_id dst;
    };

    auto render_graph::add_present_pass(rg_texture_id src_tex, rhi::texture_handle swapchain_tex) -> void
    {
        const auto swapchain_rg_tex = import_texture(swapchain_tex, rhi::image_layout::undefined);

        add_transfer_pass<present_pass_data>(
            "PresentPass",
            [src_tex, swapchain_rg_tex](pass_builder& builder, present_pass_data& data) {
                data.src = builder.read(src_tex, rhi::pipeline_stage::blit, rhi::resource_access::read,
                                        rhi::image_layout::general);
                data.dst = builder.write(swapchain_rg_tex, rhi::pipeline_stage::blit, rhi::resource_access::write,
                                         rhi::image_layout::present);
                builder.mark_sink();
            },
            [](const present_pass_data&, pass_execution_context&, rhi::command_list&) {
                // Physical copy/blit/transition will be issued here during execution phase
            });
    }

    struct clear_temporal_pass_data
    {
        inplace_vector<rg_texture_id, max_temporal_slots> targets;
    };

    auto render_graph::add_clear_temporal_pass(temporal_texture& tex, rhi::clear_color_value clear_value) -> void
    {
        track_temporal_resource(&tex);

        add_graphics_pass<clear_temporal_pass_data>(
            "ClearTemporalTexturePass",
            [&tex, clear_value](pass_builder& builder, clear_temporal_pass_data& data) {
                const auto textures = tex.get_all_textures();
                const auto views = tex.get_all_views();
                for (size_t i = 0; i < textures.size(); ++i)
                {
                    const auto imported = builder.import_texture(textures[i], views[i], rhi::image_layout::undefined);
                    const auto target =
                        builder.set_color_attachment(static_cast<uint32_t>(i), rg_color_attachment{
                                                                                   .texture = imported,
                                                                                   .load_op = rhi::load_op::clear,
                                                                                   .store_op = rhi::store_op::store,
                                                                                   .clear_value = clear_value,
                                                                               });
                    data.targets.push_back(target);
                }
                builder.mark_sink();
            },
            []([[maybe_unused]] const clear_temporal_pass_data& data, [[maybe_unused]] pass_execution_context& ctx,
               [[maybe_unused]] rhi::command_list& cmd) {
                // Color attachment load_op::clear automatically performs the clear during render pass begin
            });

        tex.invalidate();
    }

    void render_graph::track_temporal_resource(temporal_texture* tex)
    {
        if (tex == nullptr)
        {
            return;
        }
        for (const auto* tracked : _tracked_temporal_resources)
        {
            if (tracked == tex)
            {
                return;
            }
        }
        _tracked_temporal_resources.push_back(tex);
    }

    auto render_graph::get_tracked_temporal_resources() const noexcept -> span<temporal_texture* const>
    {
        return span<temporal_texture* const>{_tracked_temporal_resources.data(), _tracked_temporal_resources.size()};
    }

    auto render_graph::compile() -> expected<compiled_dag, dag_compile_error>
    {
        return _compiler.compile();
    }

    auto render_graph::execute(rhi::device& dev, const frame_sync_options& frame_sync)
        -> expected<void, execution_error>
    {
        return _executor.execute(dev, *this, frame_sync);
    }

    auto render_graph::execute_sync(rhi::device& dev, const frame_sync_options& frame_sync)
        -> expected<void, execution_error>
    {
        return execute(dev, frame_sync);
    }

    void render_graph::reset()
    {
        _compiler.reset();
        _pass_data_storage.clear();
        _tracked_temporal_resources.clear();
    }
} // namespace tempest::render_graph
