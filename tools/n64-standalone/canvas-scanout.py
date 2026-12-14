"""Expose an exact Vulkan framebuffer readout, independent of analog VI blanking."""
import sys
from pathlib import Path
root=Path(sys.argv[1])/'parallel-rdp'
def patch(file,a,b):
 p=root/file;s=p.read_text();assert s.count(a)==1,(file,a,s.count(a));p.write_text(s.replace(a,b,1))
patch('rdp_device.hpp','void *begin_read_rdram();','void *begin_read_rdram();\n\tvoid *begin_write_rdram();\n\tVulkan::ImageHandle scanout_canvas(unsigned width, unsigned height, unsigned origin, unsigned format);')
patch('rdp_device.cpp','void CommandProcessor::end_write_rdram()', '''void *CommandProcessor::begin_write_rdram()
{
	return rdram ? device.map_host_buffer(*rdram, MEMORY_ACCESS_WRITE_BIT) : nullptr;
}

Vulkan::ImageHandle CommandProcessor::scanout_canvas(unsigned width, unsigned height, unsigned origin, unsigned format)
{
	if (!width || !height || width > 640 || height > 480 || (format != 2 && format != 3))
		return {};
	unsigned bytes = width * height * (format == 3 ? 4 : 2);
	if (origin >= rdram_size || bytes > rdram_size - origin)
		return {};
	drain_command_ring();
	renderer.lock_command_processing();
	renderer.flush_and_signal();
	if (!is_host_coherent)
		renderer.resolve_coherency_external(origin, bytes);
	renderer.unlock_command_processing();
	return vi.scanout_canvas(width, height, origin, format, renderer.get_scaling_factor());
}

void CommandProcessor::end_write_rdram()''')
patch('video_interface.hpp','void scanout_memory_range(unsigned &offset, unsigned &length) const;','void scanout_memory_range(unsigned &offset, unsigned &length) const;\n\tVulkan::ImageHandle scanout_canvas(unsigned width, unsigned height, unsigned origin, unsigned format, unsigned scale);')
patch('video_interface.hpp','Vulkan::ImageHandle vram_fetch_stage(const Registers &registers,\n\t                                     unsigned scaling_factor) const;','Vulkan::ImageHandle vram_fetch_stage(const Registers &registers,\n\t                                     unsigned scaling_factor, bool exact = false) const;')
patch('video_interface.cpp','Vulkan::ImageHandle VideoInterface::vram_fetch_stage(const Registers &regs, unsigned scaling_factor) const','''Vulkan::ImageHandle VideoInterface::scanout_canvas(unsigned width, unsigned height, unsigned origin, unsigned format, unsigned scale)
{
	Registers regs = {};
	regs.status = format;
	regs.vi_offset = origin;
	regs.vi_width = width;
	regs.max_x = width * scale;
	regs.max_y = height * scale;
	auto raw = vram_fetch_stage(regs, scale, true);
	if (!raw)
		return {};
	auto info = Vulkan::ImageCreateInfo::render_target(regs.max_x, regs.max_y, VK_FORMAT_R8G8B8A8_UNORM);
	info.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
	info.initial_layout = VK_IMAGE_LAYOUT_UNDEFINED;
	auto out = device->create_image(info);
	if (!out)
		return {};
	auto cmd = device->request_command_buffer();
	cmd->image_barrier(*out, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
	                   0, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
	cmd->copy_image(*out, *raw);
	cmd->image_barrier(*out, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
	                   VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
	                   VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
	device->submit(cmd);
	return out;
}

Vulkan::ImageHandle VideoInterface::vram_fetch_stage(const Registers &regs, unsigned scaling_factor, bool exact) const''')
patch('video_interface.cpp','scanout_memory_range(offset, length);\n\t\trenderer->submit_update_upscaled_domain_external','''if (exact)
		{
			offset = regs.vi_offset;
			length = regs.vi_width * (regs.max_y / scaling_factor) * (1u << pixel_size_log2);
		}
		else
			scanout_memory_range(offset, length);
		renderer->submit_update_upscaled_domain_external''')
patch('video_interface.cpp','int extract_width = regs.max_x + 2 + 4 + int(divot) * 2;','int extract_width = exact ? regs.max_x : regs.max_x + 2 + 4 + int(divot) * 2;')
patch('video_interface.cpp','int extract_height = regs.max_y + 1 + 4;','int extract_height = exact ? regs.max_y : regs.max_y + 1 + 4;')
patch('video_interface.cpp','rt_info.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;\n\trt_info.initial_layout', 'rt_info.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | (exact ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0);\n\trt_info.initial_layout')
patch('video_interface.cpp','vram_image = device->create_image(rt_info);\n\tvram_image->set_layout', 'vram_image = device->create_image(rt_info);\n\tif (!vram_image) return {};\n\tvram_image->set_layout')
patch('video_interface.cpp','push.x_offset = divot ? -3 : -2;\n\tpush.y_offset = -2;', 'push.x_offset = exact ? 0 : divot ? -3 : -2;\n\tpush.y_offset = exact ? 0 : -2;')
patch('video_interface.cpp','VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, true);\n\n\treturn vram_image;', 'exact ? VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, true);\n\n\treturn vram_image;')
