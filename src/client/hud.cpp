/*
Minetest
Copyright (C) 2010-2013 celeron55, Perttu Ahola <celeron55@gmail.com>
Copyright (C) 2010-2013 blue42u, Jonathon Anderson <anderjon@umail.iu.edu>
Copyright (C) 2010-2013 kwolekr, Ryan Kwolek <kwolekr@minetest.net>

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU Lesser General Public License as published by
the Free Software Foundation; either version 2.1 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU Lesser General Public License for more details.

You should have received a copy of the GNU Lesser General Public License along
with this program; if not, write to the Free Software Foundation, Inc.,
51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
*/

#include "client/hud.h"
#include <cmath>
#include <algorithm>
#include "util/pointedthing.h"
#include "client/clientmap.h"
#include "settings.h"
#include "util/numeric.h"
#include "log.h"
#include "client.h"
#include "inventory.h"
#include "shader.h"
#include "client/tile.h"
#include "localplayer.h"
#include "camera.h"
#include "porting.h"
#include "fontengine.h"
#include "guiscalingfilter.h"
#include "mesh.h"
#include "wieldmesh.h"
#include "client/renderingengine.h"
#include "client/minimap.h"

#ifdef HAVE_TOUCHSCREENGUI
#include "gui/touchscreengui.h"
#endif

#define OBJECT_CROSSHAIR_LINE_SIZE 8
#define CROSSHAIR_LINE_SIZE 10

Hud::Hud(gui::IGUIEnvironment *guienv, Client *client, LocalPlayer *player,
		Inventory *inventory)
{
	driver            = RenderingEngine::get_video_driver();
	this->guienv      = guienv;
	this->client      = client;
	this->player      = player;
	this->inventory   = inventory;

	m_hud_scaling      = g_settings->getFloat("hud_scaling");
	m_scale_factor     = m_hud_scaling * RenderingEngine::getDisplayDensity();
	m_hotbar_imagesize = std::floor(HOTBAR_IMAGE_SIZE *
		RenderingEngine::getDisplayDensity() + 0.5f);
	m_hotbar_imagesize *= m_hud_scaling;
	m_padding = m_hotbar_imagesize / 12;

	for (auto &hbar_color : hbar_colors)
		hbar_color = video::SColor(255, 255, 255, 255);

	tsrc = client->getTextureSource();

	v3f crosshair_color = g_settings->getV3F("crosshair_color");
	u32 cross_r = rangelim(myround(crosshair_color.X), 0, 255);
	u32 cross_g = rangelim(myround(crosshair_color.Y), 0, 255);
	u32 cross_b = rangelim(myround(crosshair_color.Z), 0, 255);
	u32 cross_a = rangelim(g_settings->getS32("crosshair_alpha"), 0, 255);
	crosshair_argb = video::SColor(cross_a, cross_r, cross_g, cross_b);

	v3f selectionbox_color = g_settings->getV3F("selectionbox_color");
	u32 sbox_r = rangelim(myround(selectionbox_color.X), 0, 255);
	u32 sbox_g = rangelim(myround(selectionbox_color.Y), 0, 255);
	u32 sbox_b = rangelim(myround(selectionbox_color.Z), 0, 255);
	selectionbox_argb = video::SColor(255, sbox_r, sbox_g, sbox_b);

	use_crosshair_image = tsrc->isKnownSourceImage("crosshair.png");
	use_object_crosshair_image = tsrc->isKnownSourceImage("object_crosshair.png");

	m_selection_boxes.clear();
	m_halo_boxes.clear();

	std::string mode_setting = g_settings->get("node_highlighting");

	if (mode_setting == "halo") {
		m_mode = HIGHLIGHT_HALO;
	} else if (mode_setting == "none") {
		m_mode = HIGHLIGHT_NONE;
	} else {
		m_mode = HIGHLIGHT_BOX;
	}

	m_selection_material.Lighting = false;

	if (g_settings->getBool("enable_shaders")) {
		IShaderSource *shdrsrc = client->getShaderSource();
		u16 shader_id = shdrsrc->getShader(
			m_mode == HIGHLIGHT_HALO ? "selection_shader" : "default_shader", TILE_MATERIAL_ALPHA);
		m_selection_material.MaterialType = shdrsrc->getShaderInfo(shader_id).material;
	} else {
		m_selection_material.MaterialType = video::EMT_TRANSPARENT_ALPHA_CHANNEL;
	}

	if (m_mode == HIGHLIGHT_BOX) {
		m_selection_material.Thickness =
			rangelim(g_settings->getS16("selectionbox_width"), 1, 5);
	} else if (m_mode == HIGHLIGHT_HALO) {
		m_selection_material.setTexture(0, tsrc->getTextureForMesh("halo.png"));
		m_selection_material.setFlag(video::EMF_BACK_FACE_CULLING, true);
	} else {
		m_selection_material.MaterialType = video::EMT_SOLID;
	}

	// Prepare mesh for compass drawing
	m_rotation_mesh_buffer.Vertices.set_used(4);
	m_rotation_mesh_buffer.Indices.set_used(6);

	video::SColor white(255, 255, 255, 255);
	v3f normal(0.f, 0.f, 1.f);

	m_rotation_mesh_buffer.Vertices[0] = video::S3DVertex(v3f(-1.f, -1.f, 0.f), normal, white, v2f(0.f, 1.f));
	m_rotation_mesh_buffer.Vertices[1] = video::S3DVertex(v3f(-1.f,  1.f, 0.f), normal, white, v2f(0.f, 0.f));
	m_rotation_mesh_buffer.Vertices[2] = video::S3DVertex(v3f( 1.f,  1.f, 0.f), normal, white, v2f(1.f, 0.f));
	m_rotation_mesh_buffer.Vertices[3] = video::S3DVertex(v3f( 1.f, -1.f, 0.f), normal, white, v2f(1.f, 1.f));

	m_rotation_mesh_buffer.Indices[0] = 0;
	m_rotation_mesh_buffer.Indices[1] = 1;
	m_rotation_mesh_buffer.Indices[2] = 2;
	m_rotation_mesh_buffer.Indices[3] = 2;
	m_rotation_mesh_buffer.Indices[4] = 3;
	m_rotation_mesh_buffer.Indices[5] = 0;

	m_rotation_mesh_buffer.getMaterial().Lighting = false;
	m_rotation_mesh_buffer.getMaterial().MaterialType = video::EMT_TRANSPARENT_ALPHA_CHANNEL;
}

Hud::~Hud()
{
	if (!m_chest_changes.empty())
		atlas.saveDetectedChests(m_chest_changes);
	if (m_ore_cube)
		m_ore_cube->drop();
	if (m_selection_mesh)
		m_selection_mesh->drop();
}

void Hud::drawItem(const ItemStack &item, const core::rect<s32>& rect,
		bool selected)
{
	if (selected) {
		/* draw hihlighting around selected item */
		if (use_hotbar_selected_image) {
			core::rect<s32> imgrect2 = rect;
			imgrect2.UpperLeftCorner.X  -= (m_padding*2);
			imgrect2.UpperLeftCorner.Y  -= (m_padding*2);
			imgrect2.LowerRightCorner.X += (m_padding*2);
			imgrect2.LowerRightCorner.Y += (m_padding*2);
				video::ITexture *texture = tsrc->getTexture(hotbar_selected_image);
				core::dimension2di imgsize(texture->getOriginalSize());
			draw2DImageFilterScaled(driver, texture, imgrect2,
					core::rect<s32>(core::position2d<s32>(0,0), imgsize),
					NULL, hbar_colors, true);
		} else {
			video::SColor c_outside(255,255,0,0);
			//video::SColor c_outside(255,0,0,0);
			//video::SColor c_inside(255,192,192,192);
			s32 x1 = rect.UpperLeftCorner.X;
			s32 y1 = rect.UpperLeftCorner.Y;
			s32 x2 = rect.LowerRightCorner.X;
			s32 y2 = rect.LowerRightCorner.Y;
			// Black base borders
			driver->draw2DRectangle(c_outside,
				core::rect<s32>(
				v2s32(x1 - m_padding, y1 - m_padding),
				v2s32(x2 + m_padding, y1)
				), NULL);
			driver->draw2DRectangle(c_outside,
				core::rect<s32>(
				v2s32(x1 - m_padding, y2),
				v2s32(x2 + m_padding, y2 + m_padding)
				), NULL);
			driver->draw2DRectangle(c_outside,
				core::rect<s32>(
				v2s32(x1 - m_padding, y1),
					v2s32(x1, y2)
				), NULL);
			driver->draw2DRectangle(c_outside,
				core::rect<s32>(
					v2s32(x2, y1),
				v2s32(x2 + m_padding, y2)
				), NULL);
			/*// Light inside borders
			driver->draw2DRectangle(c_inside,
				core::rect<s32>(
					v2s32(x1 - padding/2, y1 - padding/2),
					v2s32(x2 + padding/2, y1)
				), NULL);
			driver->draw2DRectangle(c_inside,
				core::rect<s32>(
					v2s32(x1 - padding/2, y2),
					v2s32(x2 + padding/2, y2 + padding/2)
				), NULL);
			driver->draw2DRectangle(c_inside,
				core::rect<s32>(
					v2s32(x1 - padding/2, y1),
					v2s32(x1, y2)
				), NULL);
			driver->draw2DRectangle(c_inside,
				core::rect<s32>(
					v2s32(x2, y1),
					v2s32(x2 + padding/2, y2)
				), NULL);
			*/
		}
	}

	video::SColor bgcolor2(128, 0, 0, 0);
	if (!use_hotbar_image)
		driver->draw2DRectangle(bgcolor2, rect, NULL);
	drawItemStack(driver, g_fontengine->getFont(), item, rect, NULL,
		client, selected ? IT_ROT_SELECTED : IT_ROT_NONE);
}

//NOTE: selectitem = 0 -> no selected; selectitem 1-based
void Hud::drawItems(v2s32 upperleftpos, v2s32 screen_offset, s32 itemcount,
		s32 inv_offset, InventoryList *mainlist, u16 selectitem, u16 direction)
{
#ifdef HAVE_TOUCHSCREENGUI
	if (g_touchscreengui && inv_offset == 0)
		g_touchscreengui->resetHud();
#endif

	s32 height  = m_hotbar_imagesize + m_padding * 2;
	s32 width   = (itemcount - inv_offset) * (m_hotbar_imagesize + m_padding * 2);

	if (direction == HUD_DIR_TOP_BOTTOM || direction == HUD_DIR_BOTTOM_TOP) {
		s32 tmp = height;
		height = width;
		width = tmp;
	}

	// Position of upper left corner of bar
	v2s32 pos = screen_offset * m_scale_factor;
	pos += upperleftpos;

	// Store hotbar_image in member variable, used by drawItem()
	if (hotbar_image != player->hotbar_image) {
		hotbar_image = player->hotbar_image;
		use_hotbar_image = !hotbar_image.empty();
	}

	// Store hotbar_selected_image in member variable, used by drawItem()
	if (hotbar_selected_image != player->hotbar_selected_image) {
		hotbar_selected_image = player->hotbar_selected_image;
		use_hotbar_selected_image = !hotbar_selected_image.empty();
	}

	// draw customized item background
	if (use_hotbar_image) {
		core::rect<s32> imgrect2(-m_padding/2, -m_padding/2,
			width+m_padding/2, height+m_padding/2);
		core::rect<s32> rect2 = imgrect2 + pos;
		video::ITexture *texture = tsrc->getTexture(hotbar_image);
		core::dimension2di imgsize(texture->getOriginalSize());
		draw2DImageFilterScaled(driver, texture, rect2,
			core::rect<s32>(core::position2d<s32>(0,0), imgsize),
			NULL, hbar_colors, true);
	}

	// Draw items
	core::rect<s32> imgrect(0, 0, m_hotbar_imagesize, m_hotbar_imagesize);
	for (s32 i = inv_offset; i < itemcount && (size_t)i < mainlist->getSize(); i++) {
		s32 fullimglen = m_hotbar_imagesize + m_padding * 2;

		v2s32 steppos;
		switch (direction) {
		case HUD_DIR_RIGHT_LEFT:
			steppos = v2s32(-(m_padding + (i - inv_offset) * fullimglen), m_padding);
			break;
		case HUD_DIR_TOP_BOTTOM:
			steppos = v2s32(m_padding, m_padding + (i - inv_offset) * fullimglen);
			break;
		case HUD_DIR_BOTTOM_TOP:
			steppos = v2s32(m_padding, -(m_padding + (i - inv_offset) * fullimglen));
			break;
		default:
			steppos = v2s32(m_padding + (i - inv_offset) * fullimglen, m_padding);
			break;
		}

		drawItem(mainlist->getItem(i), (imgrect + pos + steppos), (i + 1) == selectitem);

#ifdef HAVE_TOUCHSCREENGUI
		if (g_touchscreengui)
			g_touchscreengui->registerHudItem(i, (imgrect + pos + steppos));
#endif
	}
}

bool Hud::hasElementOfType(HudElementType type)
{
	for (size_t i = 0; i != player->maxHudId(); i++) {
		HudElement *e = player->getHud(i);
		if (!e)
			continue;
		if (e->type == type)
			return true;
	}
	return false;
}

// Calculates screen position of waypoint. Returns true if waypoint is visible (in front of the player), else false.
bool Hud::calculateScreenPos(const v3s16 &camera_offset, HudElement *e, v2s32 *pos)
{
	v3f w_pos = e->world_pos * BS;
	scene::ICameraSceneNode* camera =
		RenderingEngine::get_scene_manager()->getActiveCamera();
	w_pos -= intToFloat(camera_offset, BS);
	core::matrix4 trans = camera->getProjectionMatrix();
	trans *= camera->getViewMatrix();
	f32 transformed_pos[4] = { w_pos.X, w_pos.Y, w_pos.Z, 1.0f };
	trans.multiplyWith1x4Matrix(transformed_pos);
	if (transformed_pos[3] < 0)
		return false;
	f32 zDiv = transformed_pos[3] == 0.0f ? 1.0f :
		core::reciprocal(transformed_pos[3]);
	pos->X = m_screensize.X * (0.5 * transformed_pos[0] * zDiv + 0.5);
	pos->Y = m_screensize.Y * (0.5 - transformed_pos[1] * zDiv * 0.5);
	return true;
}

void Hud::drawLuaElements(const v3s16 &camera_offset)
{
	u32 text_height = g_fontengine->getTextHeight();
	irr::gui::IGUIFont* font = g_fontengine->getFont();

	// Reorder elements by z_index
	std::vector<size_t> ids;

	for (size_t i = 0; i != player->maxHudId(); i++) {
		HudElement *e = player->getHud(i);
		if (!e)
			continue;

		auto it = ids.begin();
		while (it != ids.end() && player->getHud(*it)->z_index <= e->z_index)
			++it;

		ids.insert(it, i);
	}

	for (size_t i : ids) {
		HudElement *e = player->getHud(i);

		v2s32 pos(floor(e->pos.X * (float) m_screensize.X + 0.5),
				floor(e->pos.Y * (float) m_screensize.Y + 0.5));
		switch (e->type) {
			case HUD_ELEM_TEXT: {
				irr::gui::IGUIFont *textfont = font;
				unsigned int font_size = g_fontengine->getDefaultFontSize();

				if (e->size.X > 0)
					font_size *= e->size.X;

				if (font_size != g_fontengine->getDefaultFontSize())
					textfont = g_fontengine->getFont(font_size);

				video::SColor color(255, (e->number >> 16) & 0xFF,
										 (e->number >> 8)  & 0xFF,
										 (e->number >> 0)  & 0xFF);
				std::wstring text = unescape_translate(utf8_to_wide(e->text));
				core::dimension2d<u32> textsize = textfont->getDimension(text.c_str());
#ifdef __ANDROID__
				// The text size on Android is not proportional with the actual scaling
				irr::gui::IGUIFont *font_scaled = font_size <= 3 ?
					textfont : g_fontengine->getFont(font_size - 3);
				if (e->offset.X < -20)
					textsize = font_scaled->getDimension(text.c_str());
#endif
				v2s32 offset((e->align.X - 1.0) * (textsize.Width / 2),
				             (e->align.Y - 1.0) * (textsize.Height / 2));
				core::rect<s32> size(0, 0, e->scale.X * m_scale_factor,
				                     text_height * e->scale.Y * m_scale_factor);
				v2s32 offs(e->offset.X * m_scale_factor,
				           e->offset.Y * m_scale_factor);
#ifdef __ANDROID__
				if (e->offset.X < -20)
					font_scaled->draw(text.c_str(), size + pos + offset + offs, color);
				else
#endif
				{
					textfont->draw(text.c_str(), size + pos + offset + offs, color);
				}
				break; }
			case HUD_ELEM_STATBAR: {
				v2s32 offs(e->offset.X, e->offset.Y);
				drawStatbar(pos, HUD_CORNER_UPPER, e->dir, e->text, e->text2,
					e->number, e->item, offs, e->size);
				break; }
			case HUD_ELEM_INVENTORY: {
				InventoryList *inv = inventory->getList(e->text);
				drawItems(pos, v2s32(e->offset.X, e->offset.Y), e->number, 0,
					inv, e->item, e->dir);
				break; }
			case HUD_ELEM_WAYPOINT: {
				if (!calculateScreenPos(camera_offset, e, &pos))
					break;
				v3f p_pos = player->getPosition() / BS;
				pos += v2s32(e->offset.X, e->offset.Y);
				video::SColor color(255, (e->number >> 16) & 0xFF,
										 (e->number >> 8)  & 0xFF,
										 (e->number >> 0)  & 0xFF);
				std::wstring text = unescape_translate(utf8_to_wide(e->name));
				const std::string &unit = e->text;
				// waypoints reuse the item field to store precision, item = precision + 1
				u32 item = e->item;
				float precision = (item == 0) ? 10.0f : (item - 1.f);
				bool draw_precision = precision > 0;

				core::rect<s32> bounds(0, 0, font->getDimension(text.c_str()).Width, (draw_precision ? 2:1) * text_height);
				pos.Y += (e->align.Y - 1.0) * bounds.getHeight() / 2;
				bounds += pos;
				font->draw(text.c_str(), bounds + v2s32((e->align.X - 1.0) * bounds.getWidth() / 2, 0), color);
				if (draw_precision) {
					std::ostringstream os;
					float distance = std::floor(precision * p_pos.getDistanceFrom(e->world_pos)) / precision;
					os << distance << unit;
					text = unescape_translate(utf8_to_wide(os.str()));
					bounds.LowerRightCorner.X = bounds.UpperLeftCorner.X + font->getDimension(text.c_str()).Width;
					font->draw(text.c_str(), bounds + v2s32((e->align.X - 1.0f) * bounds.getWidth() / 2, text_height), color);
				}
				break; }
			case HUD_ELEM_IMAGE_WAYPOINT: {
				if (!calculateScreenPos(camera_offset, e, &pos))
					break;
			}
			case HUD_ELEM_IMAGE: {
				video::ITexture *texture = tsrc->getTexture(e->text);
				if (!texture)
					continue;

				const video::SColor color(255, 255, 255, 255);
				const video::SColor colors[] = {color, color, color, color};
				core::dimension2di imgsize(texture->getOriginalSize());
				v2s32 dstsize(imgsize.Width * e->scale.X * m_scale_factor,
				              imgsize.Height * e->scale.Y * m_scale_factor);
				if (e->scale.X < 0)
					dstsize.X = m_screensize.X * (e->scale.X * -0.01);
				if (e->scale.Y < 0)
					dstsize.Y = m_screensize.Y * (e->scale.Y * -0.01);
				v2s32 offset((e->align.X - 1.0) * dstsize.X / 2,
				             (e->align.Y - 1.0) * dstsize.Y / 2);
				core::rect<s32> rect(0, 0, dstsize.X, dstsize.Y);
				rect += pos + offset + v2s32(e->offset.X * m_scale_factor,
				                             e->offset.Y * m_scale_factor);
				draw2DImageFilterScaled(driver, texture, rect,
					core::rect<s32>(core::position2d<s32>(0,0), imgsize),
					NULL, colors, true);
				break; }
			case HUD_ELEM_COMPASS: {
				video::ITexture *texture = tsrc->getTexture(e->text);
				if (!texture)
					continue;

				// Positionning :
				v2s32 dstsize(e->size.X, e->size.Y);
				if (e->size.X < 0)
					dstsize.X = m_screensize.X * (e->size.X * -0.01);
				if (e->size.Y < 0)
					dstsize.Y = m_screensize.Y * (e->size.Y * -0.01);

				if (dstsize.X <= 0 || dstsize.Y <= 0)
					return; // Avoid zero divides

				// Angle according to camera view
				v3f fore(0.f, 0.f, 1.f);
				scene::ICameraSceneNode *cam = RenderingEngine::get_scene_manager()->getActiveCamera();
				cam->getAbsoluteTransformation().rotateVect(fore);
				int angle = - fore.getHorizontalAngle().Y;

				// Limit angle and ajust with given offset
				angle = (angle + (int)e->number) % 360;

				core::rect<s32> dstrect(0, 0, dstsize.X, dstsize.Y);
				dstrect += pos + v2s32(
								(e->align.X - 1.0) * dstsize.X / 2,
								(e->align.Y - 1.0) * dstsize.Y / 2) +
						v2s32(e->offset.X * m_hud_scaling, e->offset.Y * m_hud_scaling);

				switch (e->dir) {
				case HUD_COMPASS_ROTATE:
					drawCompassRotate(e, texture, dstrect, angle);
					break;
				case HUD_COMPASS_ROTATE_REVERSE:
					drawCompassRotate(e, texture, dstrect, -angle);
					break;
				case HUD_COMPASS_TRANSLATE:
					drawCompassTranslate(e, texture, dstrect, angle);
					break;
				case HUD_COMPASS_TRANSLATE_REVERSE:
					drawCompassTranslate(e, texture, dstrect, -angle);
					break;
				default:
					break;
				}
				break; }
			case HUD_ELEM_MINIMAP: {
				if (e->size.X <= 0 || e->size.Y <= 0)
					break;
				if (!client->getMinimap())
					break;
				// Draw a minimap of size "size"
				v2s32 dstsize(e->size.X * m_scale_factor,
				              e->size.Y * m_scale_factor);
				// (no percent size as minimap would likely be anamorphosed)
				v2s32 offset((e->align.X - 1.0) * dstsize.X / 2,
				             (e->align.Y - 1.0) * dstsize.Y / 2);
				core::rect<s32> rect(0, 0, dstsize.X, dstsize.Y);
				rect += pos + offset + v2s32(e->offset.X * m_scale_factor,
				                             e->offset.Y * m_scale_factor);
				client->getMinimap()->drawMinimap(rect);
				break; }
			default:
				infostream << "Hud::drawLuaElements: ignoring drawform " << e->type <<
					" of hud element ID " << i << " due to unrecognized type" << std::endl;
		}
	}
}

void Hud::drawCompassTranslate(HudElement *e, video::ITexture *texture,
		const core::rect<s32> &rect, int angle)
{
	const video::SColor color(255, 255, 255, 255);
	const video::SColor colors[] = {color, color, color, color};

	// Compute source image scaling
	core::dimension2di imgsize(texture->getOriginalSize());
	core::rect<s32> srcrect(0, 0, imgsize.Width, imgsize.Height);

	v2s32 dstsize(rect.getHeight() * e->scale.X * imgsize.Width / imgsize.Height,
			rect.getHeight() * e->scale.Y);

	// Avoid infinite loop
	if (dstsize.X <= 0 || dstsize.Y <= 0)
		return;

	core::rect<s32> tgtrect(0, 0, dstsize.X, dstsize.Y);
	tgtrect +=  v2s32(
				(rect.getWidth() - dstsize.X) / 2,
				(rect.getHeight() - dstsize.Y) / 2) +
			rect.UpperLeftCorner;

	int offset = angle * dstsize.X / 360;

	tgtrect += v2s32(offset, 0);

	// Repeat image as much as needed
	while (tgtrect.UpperLeftCorner.X > rect.UpperLeftCorner.X)
		tgtrect -= v2s32(dstsize.X, 0);

	draw2DImageFilterScaled(driver, texture, tgtrect, srcrect, &rect, colors, true);
	tgtrect += v2s32(dstsize.X, 0);

	while (tgtrect.UpperLeftCorner.X < rect.LowerRightCorner.X) {
		draw2DImageFilterScaled(driver, texture, tgtrect, srcrect, &rect, colors, true);
		tgtrect += v2s32(dstsize.X, 0);
	}
}

void Hud::drawCompassRotate(HudElement *e, video::ITexture *texture,
		const core::rect<s32> &rect, int angle)
{
	core::rect<s32> oldViewPort = driver->getViewPort();
	core::matrix4 oldProjMat = driver->getTransform(video::ETS_PROJECTION);
	core::matrix4 oldViewMat = driver->getTransform(video::ETS_VIEW);

	core::matrix4 Matrix;
	Matrix.makeIdentity();
	Matrix.setRotationDegrees(v3f(0.f, 0.f, angle));

	driver->setViewPort(rect);
	driver->setTransform(video::ETS_PROJECTION, core::matrix4());
	driver->setTransform(video::ETS_VIEW, core::matrix4());
	driver->setTransform(video::ETS_WORLD, Matrix);

	video::SMaterial &material = m_rotation_mesh_buffer.getMaterial();
	material.TextureLayer[0].Texture = texture;
	driver->setMaterial(material);
	driver->drawMeshBuffer(&m_rotation_mesh_buffer);

	driver->setTransform(video::ETS_WORLD, core::matrix4());
	driver->setTransform(video::ETS_VIEW, oldViewMat);
	driver->setTransform(video::ETS_PROJECTION, oldProjMat);

	// restore the view area
	driver->setViewPort(oldViewPort);
}

void Hud::drawStatbar(v2s32 pos, u16 corner, u16 drawdir,
		const std::string &texture, const std::string &bgtexture,
		s32 count, s32 maxcount, v2s32 offset, v2s32 size)
{
	const video::SColor color(255, 255, 255, 255);
	const video::SColor colors[] = {color, color, color, color};

	video::ITexture *stat_texture = tsrc->getTexture(texture);
	if (!stat_texture)
		return;

	video::ITexture *stat_texture_bg = nullptr;
	if (!bgtexture.empty()) {
		stat_texture_bg = tsrc->getTexture(bgtexture);
	}

	core::dimension2di srcd(stat_texture->getOriginalSize());
	core::dimension2di dstd;
	if (size == v2s32()) {
		dstd = srcd;
		dstd.Height *= m_scale_factor;
		dstd.Width  *= m_scale_factor;
		offset.X *= m_scale_factor;
		offset.Y *= m_scale_factor;
	} else {
		dstd.Height = size.Y * m_scale_factor;
		dstd.Width  = size.X * m_scale_factor;
		offset.X *= m_scale_factor;
		offset.Y *= m_scale_factor;
	}

	v2s32 p = pos;
	if (corner & HUD_CORNER_LOWER)
		p -= dstd.Height;

	p += offset;

	v2s32 steppos;
	switch (drawdir) {
		case HUD_DIR_RIGHT_LEFT:
			steppos = v2s32(-1, 0);
			break;
		case HUD_DIR_TOP_BOTTOM:
			steppos = v2s32(0, 1);
			break;
		case HUD_DIR_BOTTOM_TOP:
			steppos = v2s32(0, -1);
			break;
		default:
			// From left to right
			steppos = v2s32(1, 0);
			break;
	}

	auto calculate_clipping_rect = [] (core::dimension2di src,
			v2s32 steppos) -> core::rect<s32> {

		// Create basic rectangle
		core::rect<s32> rect(0, 0,
			src.Width  - std::abs(steppos.X) * src.Width / 2,
			src.Height - std::abs(steppos.Y) * src.Height / 2
		);
		// Move rectangle left or down
		if (steppos.X == -1)
			rect += v2s32(src.Width / 2, 0);
		if (steppos.Y == -1)
			rect += v2s32(0, src.Height / 2);
		return rect;
	};
	// Rectangles for 1/2 the actual value to display
	core::rect<s32> srchalfrect, dsthalfrect;
	// Rectangles for 1/2 the "off state" texture
	core::rect<s32> srchalfrect2, dsthalfrect2;

	if (count % 2 == 1) {
		// Need to draw halves: Calculate rectangles
		srchalfrect  = calculate_clipping_rect(srcd, steppos);
		dsthalfrect  = calculate_clipping_rect(dstd, steppos);
		srchalfrect2 = calculate_clipping_rect(srcd, steppos * -1);
		dsthalfrect2 = calculate_clipping_rect(dstd, steppos * -1);
	}

	steppos.X *= dstd.Width;
	steppos.Y *= dstd.Height;

	// Draw full textures
	for (s32 i = 0; i < count / 2; i++) {
		core::rect<s32> srcrect(0, 0, srcd.Width, srcd.Height);
		core::rect<s32> dstrect(0, 0, dstd.Width, dstd.Height);

		dstrect += p;
		draw2DImageFilterScaled(driver, stat_texture,
			dstrect, srcrect, NULL, colors, true);
		p += steppos;
	}

	if (count % 2 == 1) {
		// Draw half a texture
		draw2DImageFilterScaled(driver, stat_texture,
			dsthalfrect + p, srchalfrect, NULL, colors, true);

		if (stat_texture_bg && maxcount > count) {
			draw2DImageFilterScaled(driver, stat_texture_bg,
					dsthalfrect2 + p, srchalfrect2,
					NULL, colors, true);
			p += steppos;
		}
	}

	if (stat_texture_bg && maxcount > count / 2) {
		// Draw "off state" textures
		s32 start_offset;
		if (count % 2 == 1)
			start_offset = count / 2 + 1;
		else
			start_offset = count / 2;
		for (s32 i = start_offset; i < maxcount / 2; i++) {
			core::rect<s32> srcrect(0, 0, srcd.Width, srcd.Height);
			core::rect<s32> dstrect(0, 0, dstd.Width, dstd.Height);

			dstrect += p;
			draw2DImageFilterScaled(driver, stat_texture_bg,
					dstrect, srcrect,
					NULL, colors, true);
			p += steppos;
		}

		if (maxcount % 2 == 1) {
			draw2DImageFilterScaled(driver, stat_texture_bg,
					dsthalfrect + p, srchalfrect,
					NULL, colors, true);
		}
	}
}


void Hud::drawHotbar(u16 playeritem) {

	v2s32 centerlowerpos(m_displaycenter.X, m_screensize.Y);

	InventoryList *mainlist = inventory->getList("main");
	if (mainlist == NULL) {
		//silently ignore this we may not be initialized completely
		return;
	}

	s32 hotbar_itemcount = player->hud_hotbar_itemcount;
	s32 width = hotbar_itemcount * (m_hotbar_imagesize + m_padding * 2);
	v2s32 pos = centerlowerpos - v2s32(width / 2, m_hotbar_imagesize + m_padding * 3);

	const v2u32 &window_size = RenderingEngine::get_instance()->getWindowSize();
	if ((float) width / (float) window_size.X <=
			g_settings->getFloat("hud_hotbar_max_width")) {
		if (player->hud_flags & HUD_FLAG_HOTBAR_VISIBLE) {
			drawItems(pos, v2s32(0, 0), hotbar_itemcount, 0, mainlist, playeritem + 1, 0);
		}
	} else {
		pos.X += width/4;

		v2s32 secondpos = pos;
		pos = pos - v2s32(0, m_hotbar_imagesize + m_padding);

		if (player->hud_flags & HUD_FLAG_HOTBAR_VISIBLE) {
			drawItems(pos, v2s32(0, 0), hotbar_itemcount / 2, 0,
				mainlist, playeritem + 1, 0);
			drawItems(secondpos, v2s32(0, 0), hotbar_itemcount,
				hotbar_itemcount / 2, mainlist, playeritem + 1, 0);
		}
	}
}


void Hud::drawCrosshair()
{
	if (pointing_at_object) {
		if (use_object_crosshair_image) {
			video::ITexture *object_crosshair = tsrc->getTexture("object_crosshair.png");
			v2u32 size  = object_crosshair->getOriginalSize();
			v2s32 lsize = v2s32(m_displaycenter.X - (size.X / 2),
					m_displaycenter.Y - (size.Y / 2));
			driver->draw2DImage(object_crosshair, lsize,
					core::rect<s32>(0, 0, size.X, size.Y),
					nullptr, crosshair_argb, true);
		} else {
			driver->draw2DLine(
					m_displaycenter - v2s32(OBJECT_CROSSHAIR_LINE_SIZE,
					OBJECT_CROSSHAIR_LINE_SIZE),
					m_displaycenter + v2s32(OBJECT_CROSSHAIR_LINE_SIZE,
					OBJECT_CROSSHAIR_LINE_SIZE), crosshair_argb);
			driver->draw2DLine(
					m_displaycenter + v2s32(OBJECT_CROSSHAIR_LINE_SIZE,
					-OBJECT_CROSSHAIR_LINE_SIZE),
					m_displaycenter + v2s32(-OBJECT_CROSSHAIR_LINE_SIZE,
					OBJECT_CROSSHAIR_LINE_SIZE), crosshair_argb);
		}

		return;
	}

	if (use_crosshair_image) {
		video::ITexture *crosshair = tsrc->getTexture("crosshair.png");
		v2u32 size  = crosshair->getOriginalSize();
		v2s32 lsize = v2s32(m_displaycenter.X - (size.X / 2),
				m_displaycenter.Y - (size.Y / 2));
		driver->draw2DImage(crosshair, lsize,
				core::rect<s32>(0, 0, size.X, size.Y),
				nullptr, crosshair_argb, true);
	} else {
		driver->draw2DLine(m_displaycenter - v2s32(CROSSHAIR_LINE_SIZE, 0),
				m_displaycenter + v2s32(CROSSHAIR_LINE_SIZE, 0), crosshair_argb);
		driver->draw2DLine(m_displaycenter - v2s32(0, CROSSHAIR_LINE_SIZE),
				m_displaycenter + v2s32(0, CROSSHAIR_LINE_SIZE), crosshair_argb);
	}
}

void Hud::setSelectionPos(const v3f &pos, const v3s16 &camera_offset)
{
	m_camera_offset = camera_offset;
	m_selection_pos = pos;
	m_selection_pos_with_offset = pos - intToFloat(camera_offset, BS);
}

// Recognize game-defined ore groups and common Minetest/MineClone node names.
enum TargetType : s8 { UNKNOWN = -1, OTHER, ORE, CHEST };

static TargetType classifyTarget(const ContentFeatures &features)
{
	const std::string name = features.name.substr(features.name.find(':') + 1);
	// Match the complete word in chest_locked, ender_chest, chest_left, etc.
	if (features.getGroup("chest") > 0 ||
			("_" + name + "_").find("_chest_") != std::string::npos)
		return CHEST;
	return features.getGroup("ore") > 0 || features.getGroup("mineral") > 0 ||
			name.find("ore_") == 0 || name.find("_ore_") != std::string::npos ||
			(name.size() >= 4 && name.compare(name.size() - 4, 4, "_ore") == 0) ||
			name.find("stone_with_") == 0 || name.find("deepslate_with_") == 0 ? ORE : OTHER;
}

static video::SColor oreColor(const std::string &name)
{
	struct OreColor { const char *mineral; u32 rgb; };
	static const OreColor colors[] = {
		{"diamond", 0x41eeff}, {"mese", 0xffeb40}, {"gold", 0xffbd34},
		{"iron", 0xeab9a2}, {"copper", 0xf18651}, {"coal", 0x9ba4b6},
		{"tin", 0xc4e7ef}, {"emerald", 0x48ed89}, {"redstone", 0xff4545},
		{"lapis", 0x477eff}, {"mithril", 0x9385ff}
	};
	for (const auto &entry : colors)
		if (name.find(entry.mineral) != std::string::npos)
			return video::SColor(0xff000000 | entry.rgb);
	u32 hash = 2166136261u;
	for (unsigned char c : name)
		hash = (hash ^ c) * 16777619u;
	return video::SColor(0xff000000 | ((hash & 0xbfbfbf) | 0x404040));
}

std::string Hud::cycleOreFilter()
{
	refreshXrayTargets(floatToInt(player->getPosition(), BS));
	auto next = m_seen_ores.upper_bound(m_ore_filter);
	m_ore_filter = next == m_seen_ores.end() ? "" : *next;
	m_ore_scan_ready = false;
	return "Ore filter: " + (m_ore_filter.empty() ? std::string("all") : m_ore_filter);
}

std::string Hud::toggleChestWaypoint(const PointedThing &pointed)
{
	if (pointed.type != POINTEDTHING_NODE)
		return "Aim at a chest to mark it";
	v3s16 pos = pointed.node_undersurface;
	bool remove = atlas.chests.count(pos);
	if (!remove && classifyTarget(client->ndef()->get(client->getEnv().getMap().getNode(pos))) != CHEST)
		return "Aim at a chest to mark it";
	if (!atlas.change(Exploration::CHEST, pos, 0, remove))
		return "Could not save chest waypoint";
	return remove ? "Chest waypoint removed" : "Chest waypoint saved";
}

void Hud::recordExploration()
{
	u32 now = porting::getTimeMs();
	if (now - m_last_map_sample < 900)
		return;
	m_last_map_sample = now;
	v3s16 p = floatToInt(player->getPosition(), BS);
	ClientMap &map = client->getEnv().getClientMap();
	std::map<v3s16, u32> changes;
	// Four-node tiles sampled near the player's feet, including cave floors.
	int cx = (int)std::floor(p.X / 4.0), cz = (int)std::floor(p.Z / 4.0);
	for (int x = cx - 1; x <= cx + 1; ++x)
	for (int z = cz - 1; z <= cz + 1; ++z) {
		const v3s16 tile(x, 0, z);
		for (int y = p.Y; y >= p.Y - 8; --y) {
			MapNode node = map.getNode(v3s16(4*x + 2, y, 4*z + 2));
			if (node.getContent() == CONTENT_IGNORE)
				break;
			if (node.getContent() == CONTENT_AIR)
				continue;
			const ContentFeatures &f = client->ndef()->get(node);
			video::SColor color = f.minimap_color;
			if (!color.getAlpha())
				color = f.isLiquid() ? video::SColor(0xff4285ae) : video::SColor(0xff839575);
			color.setAlpha(255);
			auto old = atlas.tiles.find(tile);
			if (old == atlas.tiles.end() || old->second != color.color)
				changes[tile] = color.color;
			break;
		}
	}
	if (!changes.empty())
		atlas.saveTiles(changes);
}

void Hud::drawExploration(const v3s16 &offset)
{
	auto *font = g_fontengine->getFont();
	auto text = [&](const std::wstring &s, int x, int y, u32 color) {
		font->draw(s.c_str(), core::rect<s32>(x,y,x+500,y+40), video::SColor(color));
	};
	v3s16 here = floatToInt(player->getPosition(), BS);
	auto marker = [&](v3s16 p, const wchar_t *name, u32 color) {
		HudElement e{};
		e.world_pos = intToFloat(p, 1);
		v2s32 xy;
		if (calculateScreenPos(offset, &e, &xy) && xy.X >= 0 && xy.Y >= 0 &&
				xy.X < (s32)m_screensize.X && xy.Y < (s32)m_screensize.Y) {
			int dist = (int)intToFloat(p,1).getDistanceFrom(intToFloat(here,1));
			text(std::wstring(name) + L" " + std::to_wstring(dist) + L"m", xy.X, xy.Y, color);
		}
	};
	if (!map_open) {
		if (chest_esp || player->cheat_xray)
			for (const auto &p : m_chest_targets)
				if (!atlas.chests.count(p))
					marker(p, L"Chest", 0xffff65d1);
		for (auto p : atlas.chests)
			marker(p, L"Chest", 0xffff65d1);
		if (atlas.has_death)
			marker(atlas.death, L"Last death", 0xffff625b);
		return;
	}

	const int side = std::min<int>(m_screensize.X-16, m_screensize.Y-64);
	if (side < 48)
		return;
	const int left = ((int)m_screensize.X-side)/2, top = ((int)m_screensize.Y-side)/2;
	int minx = here.X, maxx = here.X, minz = here.Z, maxz = here.Z;
	auto include = [&](int x,int z) {
		minx = std::min(minx,x); maxx = std::max(maxx,x);
		minz = std::min(minz,z); maxz = std::max(maxz,z);
	};
	if (focus_death && atlas.has_death) {
		minx = atlas.death.X - 64;
		maxx = atlas.death.X + 64;
		minz = atlas.death.Z - 64;
		maxz = atlas.death.Z + 64;
	} else {
		for (const auto &tile : atlas.tiles) {
			include(4*tile.first.X,4*tile.first.Z);
			include(4*tile.first.X+4,4*tile.first.Z+4);
		}
		for (auto p : atlas.chests) include(p.X,p.Z);
		if (chest_esp || player->cheat_xray)
			for (const auto &p : m_chest_targets) include(p.X,p.Z);
		if (atlas.has_death) include(atlas.death.X,atlas.death.Z);
	}
	const float scale = (side-16.f)/std::max(32,std::max(maxx-minx,maxz-minz));
	auto pixel = [&](int x,int z) {
		return v2s32(left+side/2+(x-(minx+maxx)*0.5f)*scale,
			top+side/2-(z-(minz+maxz)*0.5f)*scale);
	};
	driver->draw2DRectangle(video::SColor(0xf5161e28),core::rect<s32>(left,top-24,left+side,top+side+24));
	const core::rect<s32> clip(left, top, left+side, top+side);
	for (const auto &tile : atlas.tiles) {
		const v2s32 a = pixel(4*tile.first.X,4*tile.first.Z+4);
		const v2s32 b = pixel(4*tile.first.X+4,4*tile.first.Z);
		driver->draw2DRectangle(video::SColor(tile.second),core::rect<s32>(a.X,a.Y,std::max(a.X+1,b.X),std::max(a.Y+1,b.Y)), &clip);
	}
	auto dot = [&](v3s16 p,u32 color,int radius) {
		v2s32 xy = pixel(p.X,p.Z);
		driver->draw2DRectangle(video::SColor(color),core::rect<s32>(xy.X-radius,xy.Y-radius,xy.X+radius+1,xy.Y+radius+1), &clip);
	};
	for (auto p : atlas.chests) dot(p,0xffff65d1,3);
	if (chest_esp || player->cheat_xray)
		for (const auto &p : m_chest_targets) dot(p,0xffff65d1,3);
	if (atlas.has_death) {
		dot(atlas.death,0xff30191b,7);
		dot(atlas.death,0xffff625b,5);
	}
	dot(here,0xffffffff,2);
	if (focus_death && atlas.has_death) {
		const auto &p = atlas.death;
		text(L"Last death  (" + std::to_wstring(p.X) + L", " + std::to_wstring(p.Y)
				+ L", " + std::to_wstring(p.Z) + L")", left+4,top-23,0xffffffff);
	} else {
		text(L"Explored map  |  North up",left+4,top-23,0xffffffff);
	}
	text(L"White: you    Pink: chest    Red: last death",left+4,top+side,0xffdfebfa);
}

namespace {
constexpr int chest_range = 20000;

bool inChestRange(const v3s16 &pos, const v3s16 &center, int radius)
{
	const s64 dx = int(pos.X) - center.X;
	const s64 dy = int(pos.Y) - center.Y;
	const s64 dz = int(pos.Z) - center.Z;
	return dx*dx + dy*dy + dz*dz <= radius*radius;
}
}

void Hud::scanLoadedChests(const v3s16 &center, u32 now)
{
	ClientMap &map = client->getEnv().getClientMap();
	if (m_chest_scan_blocks.empty() &&
			(!m_ore_scan_ready || now - m_last_chest_pass >= 1000)) {
		map.getLoadedBlockPositions(m_chest_scan_blocks);
		m_last_chest_pass = now;
	}

	const auto *defs = client->getNodeDefManager();
	for (int batch = 0; batch < 24 && !m_chest_scan_blocks.empty(); ++batch) {
		const v3s16 bp = m_chest_scan_blocks.back();
		m_chest_scan_blocks.pop_back();
		const v3s16 origin = bp * MAP_BLOCKSIZE;
		// Include blocks intersecting the edge of the sphere.
		if (!inChestRange(origin, center, chest_range + 2 * MAP_BLOCKSIZE))
			continue;
		MapBlock *block = map.getBlockNoCreateNoEx(bp);
		if (!block || block->isDummy())
			continue;
		const MapNode *nodes = block->getData();
		for (int i = 0; i < MAP_BLOCKSIZE * MAP_BLOCKSIZE * MAP_BLOCKSIZE; ++i) {
			const content_t id = nodes[i].getContent();
			if (m_target_types.size() <= id)
				m_target_types.resize(size_t(id) + 1, UNKNOWN);
			if (m_target_types[id] == UNKNOWN)
				m_target_types[id] = classifyTarget(defs->get(id));
			if (m_target_types[id] == CHEST) {
				const v3s16 pos = origin + v3s16(i % MAP_BLOCKSIZE,
						i / MAP_BLOCKSIZE % MAP_BLOCKSIZE, i / (MAP_BLOCKSIZE * MAP_BLOCKSIZE));
				if (inChestRange(pos, center, chest_range))
					rememberChest(pos);
			}
		}
	}
}

void Hud::refreshXrayTargets(const v3s16 &center)
{
	constexpr int radius = 16;
	ClientMap &map = client->getEnv().getClientMap();
	const NodeDefManager *defs = client->getNodeDefManager();
	m_ore_targets.clear();
	for (int z = -radius; z <= radius; ++z)
	for (int y = -radius; y <= radius; ++y)
	for (int x = -radius; x <= radius; ++x) {
		if (x*x + y*y + z*z > radius*radius)
			continue;
		v3s16 pos = center + v3s16(x, y, z);
		content_t id = map.getNode(pos).getContent();
		if (id == CONTENT_IGNORE || id == CONTENT_AIR)
			continue;
		if (m_target_types.size() <= id)
			m_target_types.resize(size_t(id) + 1, UNKNOWN);
		if (m_target_types[id] == UNKNOWN)
			m_target_types[id] = classifyTarget(defs->get(id));
		if (m_target_types[id] == CHEST)
			rememberChest(pos);
		else if (m_target_types[id] == ORE) {
			const std::string &name = defs->get(id).name;
			m_seen_ores.insert(name);
			if (m_ore_filter.empty() || name == m_ore_filter)
				m_ore_targets.push_back(pos);
		}
	}

	auto nearest = [&center](const v3s16 &a, const v3s16 &b) {
		return (a - center).getLengthSQ() < (b - center).getLengthSQ();
	};
	const size_t count = std::min<size_t>(32, m_ore_targets.size());
	std::partial_sort(m_ore_targets.begin(), m_ore_targets.begin() + count, m_ore_targets.end(), nearest);
	m_ore_targets.resize(count);

}

void Hud::rememberChest(const v3s16 &pos)
{
	if (m_detected_chests.insert(pos).second)
		m_chest_changes[pos] = true;
}

void Hud::refreshChestTargets(const v3s16 &center)
{
	ClientMap &map = client->getEnv().getClientMap();
	const auto *defs = client->getNodeDefManager();
	m_chest_targets.clear();
	for (auto it = m_detected_chests.begin(); it != m_detected_chests.end();) {
		if (!inChestRange(*it, center, chest_range)) {
			++it;
			continue;
		}
		const content_t id = map.getNode(*it).getContent();
		if (id != CONTENT_IGNORE && classifyTarget(defs->get(id)) != CHEST) {
			m_chest_changes[*it] = false;
			it = m_detected_chests.erase(it);
		} else {
			m_chest_targets.push_back(*it++);
		}
	}
	if (!m_chest_changes.empty() && atlas.saveDetectedChests(m_chest_changes))
		m_chest_changes.clear();
}

void Hud::drawOreBlocks(const v3f &offset)
{
	if (m_ore_targets.empty())
		return;
	if (!m_ore_cube)
		m_ore_cube = createCubeMesh(v3f(BS, BS, BS));

	ClientMap &map = client->getEnv().getClientMap();
	const NodeDefManager *defs = client->getNodeDefManager();
	video::SMaterial material;
	material.Lighting = false;
	material.FogEnable = false;
	material.TextureLayer[0].BilinearFilter = false;
	for (const v3s16 &pos : m_ore_targets) {
		const MapNode node = map.getNode(pos);
		const content_t id = node.getContent();
		// A block may be mined or unloaded between scans.
		if (id >= m_target_types.size() || m_target_types[id] != ORE)
			continue;
		const ContentFeatures &features = defs->get(id);
		video::SColor tint;
		node.getColor(features, &tint);
		core::matrix4 transform;
		transform.setTranslation(intToFloat(pos, BS) - offset);
		driver->setTransform(video::ETS_WORLD, transform);
		for (u32 face = 0; face < 6; ++face) {
			auto *buffer = m_ore_cube->getMeshBuffer(face);
			for (const auto &layer : features.tiles[face].layers) {
				auto *texture = layer.texture;
				if (layer.frames && !layer.frames->empty() && layer.animation_frame_length_ms) {
					const size_t frame = porting::getTimeMs() / layer.animation_frame_length_ms;
					texture = (*layer.frames)[frame % layer.frames->size()].texture;
				}
				if (!texture)
					continue;
				layer.applyMaterialOptions(material);
				material.setTexture(0, texture);
				setMeshBufferColor(buffer, layer.has_color ? layer.color : tint);
				driver->setMaterial(material);
				driver->drawMeshBuffer(buffer);
			}
		}
	}
	driver->setTransform(video::ETS_WORLD, core::IdentityMatrix);
}

void Hud::drawXrayTargets(Camera &camera, bool show_tracers)
{
	if (!player->cheat_xray && !chest_esp) {
		m_ore_scan_ready = false;
		return;
	}
	u32 now = porting::getTimeMs();
	scanLoadedChests(floatToInt(player->getPosition(), BS), now);
	if (!m_ore_scan_ready || now - m_last_ore_scan >= 250) {
		const auto center = floatToInt(player->getPosition(), BS);
		if (player->cheat_xray)
			refreshXrayTargets(center);
		refreshChestTargets(center);
		m_last_ore_scan = now;
		m_ore_scan_ready = true;
	}

	const v3f offset = intToFloat(camera.getOffset(), BS);
	if (player->cheat_xray)
		drawOreBlocks(offset);
	if (!show_tracers)
		return;
	v3f origin = player->getEyePosition() - offset - v3f(0, 0.35f * BS, 0);
	if (camera.getCameraMode() == CAMERA_MODE_FIRST)
		origin = camera.getCameraNode()->getAbsolutePosition() +
				camera.getDirection() * BS - v3f(0, 0.22f * BS, 0);
	video::SMaterial material;
	material.Lighting = false;
	material.FogEnable = false;
	material.ZBuffer = video::ECFN_ALWAYS;
	material.ZWriteEnable = false;
	driver->setMaterial(material);
	const v3f half(BS * 0.5f, BS * 0.5f, BS * 0.5f);
	auto drawTargets = [&](const std::vector<v3s16> &targets, video::SColor line,
			video::SColor outline) {
		for (const v3s16 &pos : targets) {
			const v3f target = intToFloat(pos, BS) - offset;
			driver->draw3DLine(origin, target, line);
			driver->draw3DBox(aabb3f(target - half, target + half), outline);
		}
	};
	if (player->cheat_xray) {
		for (const v3s16 &pos : m_ore_targets) {
			const MapNode node = client->getEnv().getMap().getNode(pos);
			const content_t id = node.getContent();
			if (id >= m_target_types.size() || m_target_types[id] != ORE)
				continue;
			const auto color = oreColor(client->ndef()->get(id).name);
			const v3f target = intToFloat(pos, BS) - offset;
			driver->draw3DLine(origin, target, color);
			driver->draw3DBox(aabb3f(target - half, target + half), color);
		}
	}
	const video::SColor chest_color(255, 255, 65, 200);
	drawTargets(m_chest_targets, chest_color, chest_color);
}

void Hud::drawSelectionMesh()
{
	if (m_mode == HIGHLIGHT_BOX) {
		// Draw 3D selection boxes
		video::SMaterial oldmaterial = driver->getMaterial2D();
		driver->setMaterial(m_selection_material);
		for (auto & selection_box : m_selection_boxes) {
			aabb3f box = aabb3f(
				selection_box.MinEdge + m_selection_pos_with_offset,
				selection_box.MaxEdge + m_selection_pos_with_offset);

			u32 r = (selectionbox_argb.getRed() *
					m_selection_mesh_color.getRed() / 255);
			u32 g = (selectionbox_argb.getGreen() *
					m_selection_mesh_color.getGreen() / 255);
			u32 b = (selectionbox_argb.getBlue() *
					m_selection_mesh_color.getBlue() / 255);
			driver->draw3DBox(box, video::SColor(255, r, g, b));
		}
		driver->setMaterial(oldmaterial);
	} else if (m_mode == HIGHLIGHT_HALO && m_selection_mesh) {
		// Draw selection mesh
		video::SMaterial oldmaterial = driver->getMaterial2D();
		driver->setMaterial(m_selection_material);
		setMeshColor(m_selection_mesh, m_selection_mesh_color);
		video::SColor face_color(0,
			MYMIN(255, m_selection_mesh_color.getRed() * 1.5),
			MYMIN(255, m_selection_mesh_color.getGreen() * 1.5),
			MYMIN(255, m_selection_mesh_color.getBlue() * 1.5));
		setMeshColorByNormal(m_selection_mesh, m_selected_face_normal,
			face_color);
		scene::IMesh* mesh = cloneMesh(m_selection_mesh);
		translateMesh(mesh, m_selection_pos_with_offset);
		u32 mc = m_selection_mesh->getMeshBufferCount();
		for (u32 i = 0; i < mc; i++) {
			scene::IMeshBuffer *buf = mesh->getMeshBuffer(i);
			driver->drawMeshBuffer(buf);
		}
		mesh->drop();
		driver->setMaterial(oldmaterial);
	}
}

void Hud::updateSelectionMesh(const v3s16 &camera_offset)
{
	m_camera_offset = camera_offset;
	if (m_mode != HIGHLIGHT_HALO)
		return;

	if (m_selection_mesh) {
		m_selection_mesh->drop();
		m_selection_mesh = NULL;
	}

	if (m_selection_boxes.empty()) {
		// No pointed object
		return;
	}

	// New pointed object, create new mesh.

	// Texture UV coordinates for selection boxes
	static f32 texture_uv[24] = {
		0,0,1,1,
		0,0,1,1,
		0,0,1,1,
		0,0,1,1,
		0,0,1,1,
		0,0,1,1
	};

	// Use single halo box instead of multiple overlapping boxes.
	// Temporary solution - problem can be solved with multiple
	// rendering targets, or some method to remove inner surfaces.
	// Thats because of halo transparency.

	aabb3f halo_box(100.0, 100.0, 100.0, -100.0, -100.0, -100.0);
	m_halo_boxes.clear();

	for (const auto &selection_box : m_selection_boxes) {
		halo_box.addInternalBox(selection_box);
	}

	m_halo_boxes.push_back(halo_box);
	m_selection_mesh = convertNodeboxesToMesh(
		m_halo_boxes, texture_uv, 0.5);
}

void Hud::resizeHotbar() {
	const v2u32 &window_size = RenderingEngine::get_instance()->getWindowSize();

	if (m_screensize != window_size) {
		m_hotbar_imagesize = floor(HOTBAR_IMAGE_SIZE *
			RenderingEngine::getDisplayDensity() + 0.5);
		m_hotbar_imagesize *= m_hud_scaling;
		m_padding = m_hotbar_imagesize / 12;
		m_screensize = window_size;
		m_displaycenter = v2s32(m_screensize.X/2,m_screensize.Y/2);
	}
}

struct MeshTimeInfo {
	u64 time;
	scene::IMesh *mesh = nullptr;
};

void drawItemStack(
		video::IVideoDriver *driver,
		gui::IGUIFont *font,
		const ItemStack &item,
		const core::rect<s32> &rect,
		const core::rect<s32> *clip,
		Client *client,
		ItemRotationKind rotation_kind,
		const v3s16 &angle,
		const v3s16 &rotation_speed)
{
	static MeshTimeInfo rotation_time_infos[IT_ROT_NONE];

	if (item.empty()) {
		if (rotation_kind < IT_ROT_NONE && rotation_kind != IT_ROT_OTHER) {
			rotation_time_infos[rotation_kind].mesh = NULL;
		}
		return;
	}

	const ItemDefinition &def = item.getDefinition(client->idef());
	ItemMesh *imesh = client->idef()->getWieldMesh(def.name, client);

	if (imesh && imesh->mesh) {
		scene::IMesh *mesh = imesh->mesh;
		driver->clearZBuffer();
		s32 delta = 0;
		if (rotation_kind < IT_ROT_NONE) {
			MeshTimeInfo &ti = rotation_time_infos[rotation_kind];
			if (mesh != ti.mesh && rotation_kind != IT_ROT_OTHER) {
				ti.mesh = mesh;
				ti.time = porting::getTimeMs();
			} else {
				delta = porting::getDeltaMs(ti.time, porting::getTimeMs()) % 100000;
			}
		}
		core::rect<s32> oldViewPort = driver->getViewPort();
		core::matrix4 oldProjMat = driver->getTransform(video::ETS_PROJECTION);
		core::matrix4 oldViewMat = driver->getTransform(video::ETS_VIEW);
		core::rect<s32> viewrect = rect;
		if (clip)
			viewrect.clipAgainst(*clip);

		core::matrix4 ProjMatrix;
		ProjMatrix.buildProjectionMatrixOrthoLH(2.0f, 2.0f, -1.0f, 100.0f);

		core::matrix4 ViewMatrix;
		ViewMatrix.buildProjectionMatrixOrthoLH(
			2.0f * viewrect.getWidth() / rect.getWidth(),
			2.0f * viewrect.getHeight() / rect.getHeight(),
			-1.0f,
			100.0f);
		ViewMatrix.setTranslation(core::vector3df(
			1.0f * (rect.LowerRightCorner.X + rect.UpperLeftCorner.X -
					viewrect.LowerRightCorner.X - viewrect.UpperLeftCorner.X) /
					viewrect.getWidth(),
			1.0f * (viewrect.LowerRightCorner.Y + viewrect.UpperLeftCorner.Y -
					rect.LowerRightCorner.Y - rect.UpperLeftCorner.Y) /
					viewrect.getHeight(),
			0.0f));

		driver->setTransform(video::ETS_PROJECTION, ProjMatrix);
		driver->setTransform(video::ETS_VIEW, ViewMatrix);

		core::matrix4 matrix;
		matrix.makeIdentity();

		static thread_local bool enable_animations =
			g_settings->getBool("inventory_items_animations");

		if (enable_animations) {
			float timer_f = (float) delta / 5000.f;
			matrix.setRotationDegrees(v3f(
				angle.X + rotation_speed.X * 3.60f * timer_f,
				angle.Y + rotation_speed.Y * 3.60f * timer_f,
				angle.Z + rotation_speed.Z * 3.60f * timer_f)
			);
		}

		driver->setTransform(video::ETS_WORLD, matrix);
		driver->setViewPort(viewrect);

		video::SColor basecolor =
			client->idef()->getItemstackColor(item, client);

		u32 mc = mesh->getMeshBufferCount();
		for (u32 j = 0; j < mc; ++j) {
			scene::IMeshBuffer *buf = mesh->getMeshBuffer(j);
			// we can modify vertices relatively fast,
			// because these meshes are not buffered.
			assert(buf->getHardwareMappingHint_Vertex() == scene::EHM_NEVER);
			video::SColor c = basecolor;

			if (imesh->buffer_colors.size() > j) {
				ItemPartColor *p = &imesh->buffer_colors[j];
				if (p->override_base)
					c = p->color;
			}

			if (imesh->needs_shading)
				colorizeMeshBuffer(buf, &c);
			else
				setMeshBufferColor(buf, c);

			video::SMaterial &material = buf->getMaterial();
			material.MaterialType = video::EMT_TRANSPARENT_ALPHA_CHANNEL_REF;
			material.Lighting = false;
			driver->setMaterial(material);
			driver->drawMeshBuffer(buf);
		}

		driver->setTransform(video::ETS_VIEW, oldViewMat);
		driver->setTransform(video::ETS_PROJECTION, oldProjMat);
		driver->setViewPort(oldViewPort);

		// draw the inventory_overlay
		if (def.type == ITEM_NODE && def.inventory_image.empty() &&
				!def.inventory_overlay.empty()) {
			ITextureSource *tsrc = client->getTextureSource();
			video::ITexture *overlay_texture = tsrc->getTexture(def.inventory_overlay);
			core::dimension2d<u32> dimens = overlay_texture->getOriginalSize();
			core::rect<s32> srcrect(0, 0, dimens.Width, dimens.Height);
			draw2DImageFilterScaled(driver, overlay_texture, rect, srcrect, clip, 0, true);
		}
	}

	if (def.type == ITEM_TOOL && item.wear != 0) {
		// Draw a progressbar
		float barheight = static_cast<float>(rect.getHeight()) / 16;
		float barpad_x = static_cast<float>(rect.getWidth()) / 16;
		float barpad_y = static_cast<float>(rect.getHeight()) / 16;

		core::rect<s32> progressrect(
			rect.UpperLeftCorner.X + barpad_x,
			rect.LowerRightCorner.Y - barpad_y - barheight,
			rect.LowerRightCorner.X - barpad_x,
			rect.LowerRightCorner.Y - barpad_y);

		// Shrink progressrect by amount of tool damage
		float wear = item.wear / 65535.0f;
		int progressmid =
			wear * progressrect.UpperLeftCorner.X +
			(1 - wear) * progressrect.LowerRightCorner.X;

		// Compute progressbar color
		//   wear = 0.0: green
		//   wear = 0.5: yellow
		//   wear = 1.0: red
		video::SColor color(255, 255, 255, 255);
		int wear_i = MYMIN(std::floor(wear * 600), 511);
		wear_i = MYMIN(wear_i + 10, 511);

		if (wear_i <= 255)
			color.set(255, wear_i, 255, 0);
		else
			color.set(255, 255, 511 - wear_i, 0);

		core::rect<s32> progressrect2 = progressrect;
		progressrect2.LowerRightCorner.X = progressmid;
		driver->draw2DRectangle(color, progressrect2, clip);

		color = video::SColor(255, 0, 0, 0);
		progressrect2 = progressrect;
		progressrect2.UpperLeftCorner.X = progressmid;
		driver->draw2DRectangle(color, progressrect2, clip);
	}

	if (font != NULL && item.count >= 2) {
		// Get the item count as a string
		std::string text = itos(item.count);
		v2u32 dim = font->getDimension(utf8_to_wide(text).c_str());
		v2s32 sdim(dim.X, dim.Y);

		core::rect<s32> rect2(
			/*rect.UpperLeftCorner,
			core::dimension2d<u32>(rect.getWidth(), 15)*/
			rect.LowerRightCorner - sdim,
			sdim
		);

		video::SColor bgcolor(128, 0, 0, 0);
		driver->draw2DRectangle(bgcolor, rect2, clip);

		video::SColor color(255, 255, 255, 255);
		font->draw(text.c_str(), rect2, color, false, false, clip);
	}
}

void drawItemStack(
		video::IVideoDriver *driver,
		gui::IGUIFont *font,
		const ItemStack &item,
		const core::rect<s32> &rect,
		const core::rect<s32> *clip,
		Client *client,
		ItemRotationKind rotation_kind)
{
	drawItemStack(driver, font, item, rect, clip, client, rotation_kind,
		v3s16(0, 0, 0), v3s16(0, 100, 0));
}
