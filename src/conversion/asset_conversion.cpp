#include "conversion/asset_conversion.h"

#include <algorithm>
#include <cstring>
#include <optional>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QSaveFile>
#include <QSet>
#include <QTextStream>

#include "archive/path_safety.h"
#include "formats/bsp_decompiler.h"
#include "formats/bsp_preview.h"
#include "formats/cinematic.h"
#include "formats/idtech4_map.h"
#include "formats/idwav_audio.h"
#include "formats/image_loader.h"
#include "formats/image_writer.h"
#include "formats/model.h"

namespace {
using PakFu::Conversion::AssetCategory;
using PakFu::Conversion::AssetConversionInput;
using PakFu::Conversion::AssetConversionOptions;
using PakFu::Conversion::AssetConversionResult;
using PakFu::Conversion::DoomMapGroup;

constexpr qint64 kMetadataReadLimit = 64LL * 1024 * 1024;

bool contains_ext(const QSet<QString>& set, const QString& name) {
	return set.contains(PakFu::Conversion::file_ext_lower(name));
}

bool is_image_name(const QString& name) {
	static const QSet<QString> kExts = {
		"bmp", "dds", "ftx", "gif", "jpg", "jpeg", "lmp", "m8", "m32", "mip", "pcx", "png", "swl",
		"tga", "tif", "tiff", "wal",
	};
	return contains_ext(kExts, name);
}

bool is_video_name(const QString& name) {
	static const QSet<QString> kExts = {"avi", "bik", "cin", "mkv", "mp4", "ogv", "roq", "webm"};
	return contains_ext(kExts, name);
}

bool is_sound_name(const QString& name) {
	static const QSet<QString> kExts = {"idwav", "mp3", "ogg", "wav"};
	return is_idwav_file_name(name) || contains_ext(kExts, name);
}

bool is_archive_name(const QString& name) {
	static const QSet<QString> kExts = {
		"pak", "sin", "pk3", "pk4", "pkz", "zip", "wad", "wad2", "wad3", "resources",
	};
	return contains_ext(kExts, name);
}

bool is_model_name(const QString& name) {
	static const QSet<QString> kExts = {
		"3ds", "ase", "blwo", "dpm", "fm", "glm", "iqm", "lwo", "md2", "md3", "md4", "md5mesh", "mdc",
		"mdl", "mdm", "mdr", "obj", "skb", "skd", "smd", "tan",
	};
	return contains_ext(kExts, name);
}

QString canonical_doom_lump_name(QString name) {
	name = name.trimmed();
	name.replace('\\', '/');
	const int slash = name.lastIndexOf('/');
	if (slash >= 0) {
		name = name.mid(slash + 1);
	}
	const int dot = name.indexOf('.');
	if (dot > 0) {
		name = name.left(dot);
	}
	const int us = name.lastIndexOf('_');
	if (us > 0 && us + 1 < name.size()) {
		bool numeric_suffix = true;
		for (int i = us + 1; i < name.size(); ++i) {
			if (!name[i].isDigit()) {
				numeric_suffix = false;
				break;
			}
		}
		if (numeric_suffix) {
			name = name.left(us);
		}
	}
	return name.toUpper();
}

bool is_doom_map_marker_name(const QString& name) {
	const QString n = canonical_doom_lump_name(name);
	if (n.size() == 4 && n[0] == 'E' && n[2] == 'M' && n[1].isDigit() && n[3].isDigit()) {
		return true;
	}
	return n.size() == 5 && n.startsWith("MAP") && n[3].isDigit() && n[4].isDigit();
}

bool is_doom_map_lump_name(const QString& name) {
	static const QSet<QString> kLumps = {
		"BEHAVIOR", "BLOCKMAP", "GL_NODES", "GL_PORTALS", "GL_PVS", "GL_SEGS", "GL_SSECT",
		"GL_VERT",  "LEAFS",    "LINEDEFS", "NODES",      "REJECT", "SECTORS", "SEGS",
		"SCRIPTS",  "SIDEDEFS", "SSECTORS", "TEXTMAP",    "THINGS", "VERTEXES", "ZNODES",
	};
	return kLumps.contains(canonical_doom_lump_name(name));
}

bool is_map_name(const QString& name) {
	const QString ext = PakFu::Conversion::file_ext_lower(name);
	return ext == "bsp" || ext == "map" || ext == "proc" || is_doom_map_marker_name(name);
}

bool is_text_name(const QString& name) {
	static const QSet<QString> kExts = {
		"af", "ammo", "anim", "arena", "bot", "bset", "c", "cam", "camera", "campaign", "cfg",
		"char", "config", "decl", "def", "efx", "ent", "gui", "guide", "h", "ini", "json",
		"lang", "lip", "lipsync", "log", "lst", "map", "md", "menu", "mtr", "mus", "npc",
		"pd", "proc", "qc", "rc", "sab", "script", "shader", "shaderlist", "siege", "skin",
		"snd", "sndshd", "st", "tik", "tlk", "txt", "vdf", "veh", "viseme", "voice", "weap",
		"xml",
	};
	return contains_ext(kExts, name);
}

QString clean_relative_path(const AssetConversionInput& input, bool preserve_layout) {
	QString rel = preserve_layout ? input.relative_path : QFileInfo(input.relative_path).fileName();
	if (rel.trimmed().isEmpty()) {
		rel = input.display_name;
	}
	if (rel.trimmed().isEmpty() && !input.source_path.isEmpty()) {
		rel = QFileInfo(input.source_path).fileName();
	}
	rel = normalize_archive_entry_name(rel);
	if (rel.isEmpty() || rel.endsWith('/') || !is_safe_archive_entry_name(rel)) {
		rel = QFileInfo(input.display_name).fileName();
	}
	if (rel.isEmpty()) {
		rel = "asset";
	}
	return rel;
}

QString output_path_for(const AssetConversionInput& input,
                        const AssetConversionOptions& options,
                        AssetCategory category) {
	QDir base(options.output_dir);
	if (options.create_category_subdirs) {
		base = QDir(base.filePath(PakFu::Conversion::category_folder_name(category)));
	}
	return base.filePath(clean_relative_path(input, options.preserve_selection_layout));
}

AssetConversionResult fail_result(const QString& message) {
	AssetConversionResult result;
	result.ok = false;
	result.error = message;
	return result;
}

AssetConversionResult skipped_result(const QString& message) {
	AssetConversionResult result;
	result.skipped = true;
	result.message = message;
	return result;
}

bool read_input_bytes(const AssetConversionInput& input, QByteArray* out, QString* error) {
	if (!input.bytes.isNull()) {
		*out = input.bytes;
		return true;
	}
	QFile file(input.source_path);
	if (!file.open(QIODevice::ReadOnly)) {
		if (error) {
			*error = QString("Unable to open source file: %1").arg(input.source_path);
		}
		return false;
	}
	*out = file.readAll();
	return true;
}

qint64 payload_size_for(const AssetConversionInput& input, const QByteArray& loaded_bytes) {
	if (!loaded_bytes.isNull()) {
		return loaded_bytes.size();
	}
	if (!input.bytes.isNull()) {
		return input.bytes.size();
	}
	const QFileInfo info(input.source_path);
	return info.exists() ? info.size() : -1;
}

bool ensure_can_write(const QString& path, bool overwrite, QString* error) {
	const QFileInfo info(path);
	QDir dir(info.absolutePath());
	if (!dir.exists() && !dir.mkpath(".")) {
		if (error) {
			*error = QString("Unable to create output directory: %1").arg(info.absolutePath());
		}
		return false;
	}
	if (!overwrite && info.exists()) {
		if (error) {
			*error = QString("Output already exists: %1").arg(path);
		}
		return false;
	}
	return true;
}

bool copy_or_write_input(const AssetConversionInput& input, const QString& dest_path, QString* error, bool overwrite) {
	if (!input.source_path.isEmpty()) {
		return PakFu::Conversion::copy_file_stream(input.source_path, dest_path, error, overwrite);
	}
	if (!input.bytes.isNull()) {
		return PakFu::Conversion::write_bytes_file(dest_path, input.bytes, error, overwrite);
	}
	if (error) {
		*error = QString("No source file is available for copy-through conversion: %1").arg(input.display_name);
	}
	return false;
}

QByteArray pcm_to_wav_bytes(const QByteArray& pcm, const CinematicInfo& info) {
	const int channels = std::max(1, info.audio_channels);
	const int sample_rate = std::max(1, info.audio_sample_rate);
	const int bytes_per_sample = std::clamp(info.audio_bytes_per_sample, 1, 2);
	QByteArray data = pcm;

	if (bytes_per_sample == 1 && info.audio_signed) {
		for (char& c : data) {
			const int s = static_cast<signed char>(c);
			c = static_cast<char>(std::clamp(s + 128, 0, 255));
		}
	}

	QByteArray out;
	auto append_u16 = [&out](quint16 v) {
		out.append(static_cast<char>(v & 0xff));
		out.append(static_cast<char>((v >> 8) & 0xff));
	};
	auto append_u32 = [&out](quint32 v) {
		out.append(static_cast<char>(v & 0xff));
		out.append(static_cast<char>((v >> 8) & 0xff));
		out.append(static_cast<char>((v >> 16) & 0xff));
		out.append(static_cast<char>((v >> 24) & 0xff));
	};

	const quint32 data_size = static_cast<quint32>(data.size());
	const quint16 bits_per_sample = static_cast<quint16>(bytes_per_sample * 8);
	const quint32 byte_rate = static_cast<quint32>(sample_rate * channels * bytes_per_sample);
	const quint16 block_align = static_cast<quint16>(channels * bytes_per_sample);
	const quint32 riff_size = 36u + data_size;

	out.reserve(static_cast<int>(riff_size + 8u));
	out.append("RIFF", 4);
	append_u32(riff_size);
	out.append("WAVE", 4);
	out.append("fmt ", 4);
	append_u32(16);
	append_u16(1);
	append_u16(static_cast<quint16>(channels));
	append_u32(static_cast<quint32>(sample_rate));
	append_u32(byte_rate);
	append_u16(block_align);
	append_u16(bits_per_sample);
	out.append("data", 4);
	append_u32(data_size);
	out.append(data);
	return out;
}

bool write_model_obj(const LoadedModel& model, const QString& out_path, QString* error, bool overwrite) {
	if (!ensure_can_write(out_path, overwrite, error)) {
		return false;
	}
	QSaveFile out(out_path);
	if (!out.open(QIODevice::WriteOnly | QIODevice::Text)) {
		if (error) {
			*error = QString("Unable to write OBJ file: %1").arg(out_path);
		}
		return false;
	}
	QTextStream s(&out);
	s << "# PakFu generated OBJ\n";
	s << "# format: " << model.format << "\n";
	for (const ModelVertex& v : model.mesh.vertices) {
		s << "v " << v.px << " " << v.py << " " << v.pz << "\n";
	}
	for (const ModelVertex& v : model.mesh.vertices) {
		s << "vt " << v.u << " " << (1.0f - v.v) << "\n";
	}
	for (const ModelVertex& v : model.mesh.vertices) {
		s << "vn " << v.nx << " " << v.ny << " " << v.nz << "\n";
	}
	for (int tri = 0; tri * 3 + 2 < model.mesh.indices.size(); ++tri) {
		const int base = tri * 3;
		const int i0 = static_cast<int>(model.mesh.indices[base + 0]) + 1;
		const int i1 = static_cast<int>(model.mesh.indices[base + 1]) + 1;
		const int i2 = static_cast<int>(model.mesh.indices[base + 2]) + 1;
		s << "f " << i0 << "/" << i0 << "/" << i0 << " "
		  << i1 << "/" << i1 << "/" << i1 << " "
		  << i2 << "/" << i2 << "/" << i2 << "\n";
	}
	return out.commit();
}

QString model_summary_text(const LoadedModel& model) {
	QString text;
	QTextStream s(&text);
	s << "Format: " << model.format << "\n";
	s << "Frames: " << model.frame_count << "\n";
	s << "Surface count: " << model.surface_count << "\n";
	s << "Vertices: " << model.mesh.vertices.size() << "\n";
	s << "Triangles: " << (model.mesh.indices.size() / 3) << "\n";
	s << "Bounds min: " << model.mesh.mins.x() << ", " << model.mesh.mins.y() << ", " << model.mesh.mins.z() << "\n";
	s << "Bounds max: " << model.mesh.maxs.x() << ", " << model.mesh.maxs.y() << ", " << model.mesh.maxs.z() << "\n";
	if (!model.surfaces.isEmpty()) {
		s << "Surfaces:\n";
		for (const ModelSurface& surface : model.surfaces) {
			s << "  - " << (surface.name.isEmpty() ? "<unnamed>" : surface.name)
			  << " shader=" << (surface.shader.isEmpty() ? "<none>" : surface.shader)
			  << " indices=" << surface.index_count << "\n";
		}
	}
	return text;
}

QString bsp_summary_text(const QByteArray& bytes, const QString& file_name) {
	QString text;
	QTextStream s(&text);
	QString version_err;
	const int version = bsp_version_bytes(bytes, &version_err);
	QString family_err;
	const BspFamily family = bsp_family_bytes(bytes, &family_err);

	s << "File: " << file_name << "\n";
	if (version >= 0) {
		s << "Version: " << version << "\n";
	} else if (!version_err.isEmpty()) {
		s << "Version: " << version_err << "\n";
	}
	switch (family) {
		case BspFamily::Quake1:
			s << "Family: Quake 1\n";
			break;
		case BspFamily::Quake2:
			s << "Family: Quake 2\n";
			break;
		case BspFamily::Heretic2:
			s << "Family: Heretic II\n";
			break;
		case BspFamily::Quake3:
			s << "Family: Quake 3\n";
			break;
		case BspFamily::Unknown:
		default:
			s << "Family: Unknown\n";
			if (!family_err.isEmpty()) {
				s << "Family note: " << family_err << "\n";
			}
			break;
	}

	BspMesh mesh;
	QString mesh_err;
	if (load_bsp_mesh_bytes(bytes, file_name, &mesh, &mesh_err, false)) {
		s << "Vertices: " << mesh.vertices.size() << "\n";
		s << "Triangles: " << (mesh.indices.size() / 3) << "\n";
		s << "Surfaces: " << mesh.surfaces.size() << "\n";
		s << "Bounds min: " << mesh.mins.x() << ", " << mesh.mins.y() << ", " << mesh.mins.z() << "\n";
		s << "Bounds max: " << mesh.maxs.x() << ", " << mesh.maxs.y() << ", " << mesh.maxs.z() << "\n";
	} else if (!mesh_err.isEmpty()) {
		s << "Mesh parse: " << mesh_err << "\n";
	}
	return text;
}

QString map_summary_text(const QByteArray& bytes, const QString& file_name) {
	if (PakFu::Conversion::file_ext_lower(file_name) == "bsp") {
		return bsp_summary_text(bytes, file_name);
	}
	if (is_idtech4_map_text_file(file_name)) {
		const IdTech4MapInspectResult inspected = inspect_idtech4_map_bytes(bytes, file_name);
		if (inspected.ok()) {
			return inspected.summary;
		}
		return QString("File: %1\nType: idTech4/source map artifact\nInspect error: %2\n")
		  .arg(file_name, inspected.error.isEmpty() ? "Unable to inspect map artifact." : inspected.error);
	}
	return QString("File: %1\nType: Map\nInspect error: unsupported map artifact.\n").arg(file_name);
}

AssetConversionResult convert_image(const AssetConversionInput& input,
                                    const AssetConversionOptions& options,
                                    const PakFu::Palettes::PaletteSet& palettes,
                                    QByteArray source_bytes,
                                    QString target_path) {
	const QString ext = PakFu::Conversion::file_ext_lower(input.display_name);
	const QString requested = options.image_format.trimmed().isEmpty() ? "png" : options.image_format.trimmed();
	const QString format = normalize_image_write_format(requested);
	if (format.isEmpty() || !supported_image_write_formats().contains(format)) {
		return fail_result(QString("Unsupported image output format: %1").arg(requested));
	}

	QVector<QRgb> embedded_palette;
	QString embedded_err;
	const bool has_embedded_palette =
	  PakFu::Palettes::extract_embedded_palette_256(source_bytes, input.display_name, &embedded_palette, &embedded_err);

	auto palette_for_mode = [&](PakFu::Palettes::PaletteMode mode) -> const QVector<QRgb>* {
		switch (mode) {
			case PakFu::Palettes::PaletteMode::Quake1:
				return palettes.quake1.size() == 256 ? &palettes.quake1 : nullptr;
			case PakFu::Palettes::PaletteMode::Quake2:
				return palettes.quake2.size() == 256 ? &palettes.quake2 : nullptr;
			case PakFu::Palettes::PaletteMode::Embedded:
				return has_embedded_palette ? &embedded_palette : nullptr;
			case PakFu::Palettes::PaletteMode::Game:
				return palettes.game.size() == 256 ? &palettes.game : nullptr;
			case PakFu::Palettes::PaletteMode::Adaptive:
			case PakFu::Palettes::PaletteMode::Auto:
				break;
		}
		return nullptr;
	};

	const QVector<QRgb>* decode_palette = nullptr;
	if (ext == "wal" || ext == "mip" || ext == "lmp") {
		if (options.palette_source == PakFu::Palettes::PaletteMode::Quake1 ||
		    options.palette_source == PakFu::Palettes::PaletteMode::Quake2 ||
		    options.palette_source == PakFu::Palettes::PaletteMode::Embedded ||
		    options.palette_source == PakFu::Palettes::PaletteMode::Game) {
			decode_palette = palette_for_mode(options.palette_source);
			if (!decode_palette) {
				return fail_result(QString("Selected source palette is not available for %1: %2")
				                     .arg(input.display_name, PakFu::Palettes::palette_mode_key(options.palette_source)));
			}
		} else if (ext == "wal") {
			decode_palette = palettes.quake2.size() == 256 ? &palettes.quake2 : nullptr;
			if (!decode_palette) {
				return fail_result(QString("WAL input requires a Quake II palette: %1").arg(input.display_name));
			}
		} else if (has_embedded_palette) {
			decode_palette = &embedded_palette;
		} else if (palettes.quake1.size() == 256) {
			decode_palette = &palettes.quake1;
		}
	}

	QString target_description;
	const QVector<QRgb>* target_palette =
	  PakFu::Palettes::select_palette(options.palette_target, format, palettes,
	                                  has_embedded_palette ? &embedded_palette : nullptr,
	                                  &target_description);
	if (image_write_format_is_paletted(format) &&
	    (options.palette_target == PakFu::Palettes::PaletteMode::Embedded) &&
	    (!target_palette || target_palette->size() != 256)) {
		return fail_result(embedded_err.isEmpty()
		                     ? QString("No embedded source palette is available for %1.").arg(input.display_name)
		                     : embedded_err);
	}
	if (format == "wal" && (!target_palette || target_palette->size() != 256)) {
		return fail_result(QString("WAL output requires a 256-color Quake II or explicit target palette: %1").arg(input.display_name));
	}

	AssetConversionResult result;
	const int first_mip = qMax(0, options.image_mip_level);
	const int max_mips = options.image_all_mips
	                       ? ((ext == "m8") ? 16 : ((ext == "wal" || ext == "swl" || ext == "mip") ? 4 : 1))
	                       : 1;

	for (int mip_offset = 0; mip_offset < max_mips; ++mip_offset) {
		ImageDecodeOptions decode_opts;
		decode_opts.palette = decode_palette;
		decode_opts.mip_level = first_mip + mip_offset;
		const ImageDecodeResult decoded = decode_image_bytes(source_bytes, input.display_name, decode_opts);
		if (!decoded.ok()) {
			if (mip_offset > 0 && options.image_all_mips) {
				break;
			}
			return fail_result(decoded.error.isEmpty() ? QString("Unable to decode image: %1").arg(input.display_name) : decoded.error);
		}

		QImage image = decoded.image;
		if (image_write_format_is_paletted(format) && target_palette && target_palette->size() == 256) {
			PakFu::Palettes::RemapOptions remap;
			remap.dither = options.image_dither;
			remap.alpha_threshold = options.image_alpha_threshold;
			QString remap_err;
			const QImage remapped = PakFu::Palettes::remap_to_palette(image, *target_palette, remap, &remap_err);
			if (remapped.isNull()) {
				return fail_result(remap_err.isEmpty() ? QString("Unable to remap palette: %1").arg(input.display_name) : remap_err);
			}
			image = remapped;
		}

		QString dest = PakFu::Conversion::change_file_extension(target_path, format);
		if (options.image_all_mips || first_mip > 0) {
			const QFileInfo info(dest);
			dest = QDir(info.absolutePath()).filePath(
			  QString("%1_mip%2.%3").arg(info.completeBaseName()).arg(first_mip + mip_offset).arg(format));
		}

		ImageWriteOptions write_opts;
		write_opts.format = format;
		write_opts.quality = options.image_quality;
		write_opts.compression = options.image_compression;
		write_opts.dither = options.image_dither;
		write_opts.alpha_threshold = options.image_alpha_threshold;
		write_opts.protect_fullbright_indexes = true;
		write_opts.embed_palette = options.image_embed_palette;
		write_opts.palette = target_palette;
		write_opts.texture_name = QFileInfo(dest).completeBaseName();
		QString write_err;
		if (!ensure_can_write(dest, options.overwrite, &write_err) ||
		    !write_image_file(image, dest, write_opts, &write_err)) {
			return fail_result(write_err.isEmpty() ? QString("Unable to write converted image: %1").arg(dest) : write_err);
		}
		result.output_paths.push_back(dest);
	}

	result.ok = !result.output_paths.isEmpty();
	if (!result.ok) {
		result.error = QString("No image mip levels were converted: %1").arg(input.display_name);
	}
	return result;
}

AssetConversionResult convert_sound(const AssetConversionInput& input,
                                    const AssetConversionOptions& options,
                                    const QByteArray& source_bytes,
                                    const QString& source_path,
                                    QString target_path) {
	(void)source_path;
	AssetConversionResult result;
	QString err;
	const QString ext = PakFu::Conversion::file_ext_lower(input.display_name);
	if (options.sound_mode == "copy") {
		if (!copy_or_write_input(input, target_path, &err, options.overwrite)) {
			return fail_result(err);
		}
		result.ok = true;
		result.output_paths.push_back(target_path);
		return result;
	}

	if (is_idwav_file_name(input.display_name)) {
		const IdWavDecodeResult decoded = decode_idwav_to_wav_bytes(source_bytes);
		if (!decoded.ok()) {
			return fail_result(decoded.error.isEmpty() ? QString("Unable to decode IDWAV: %1").arg(input.display_name) : decoded.error);
		}
		target_path = PakFu::Conversion::change_file_extension(target_path, "wav");
		if (!PakFu::Conversion::write_bytes_file(target_path, decoded.wav_bytes, &err, options.overwrite)) {
			return fail_result(err);
		}
		result.ok = true;
		result.output_paths.push_back(target_path);
		return result;
	}

	if (ext == "wav") {
		target_path = PakFu::Conversion::change_file_extension(target_path, "wav");
		if (!PakFu::Conversion::write_bytes_file(target_path, source_bytes, &err, options.overwrite)) {
			return fail_result(err);
		}
		result.ok = true;
		result.output_paths.push_back(target_path);
		return result;
	}

	if (!copy_or_write_input(input, target_path, &err, options.overwrite)) {
		return fail_result(err);
	}
	result.ok = true;
	result.output_paths.push_back(target_path);
	const QString meta_path = PakFu::Conversion::change_file_extension(target_path, "txt");
	const QString meta = QString("File: %1\nType: sound\nConversion: copied source; no built-in decoder for this format.\nBytes: %2\n")
	                       .arg(input.display_name)
	                       .arg(payload_size_for(input, source_bytes));
	if (PakFu::Conversion::write_bytes_file(meta_path, meta.toUtf8(), nullptr, options.overwrite)) {
		result.output_paths.push_back(meta_path);
	}
	return result;
}

AssetConversionResult convert_video(const AssetConversionInput& input,
                                    const AssetConversionOptions& options,
                                    const QByteArray& source_bytes,
                                    const QString& source_path,
                                    QString target_path) {
	AssetConversionResult result;
	QString err;
	const QString ext = PakFu::Conversion::file_ext_lower(input.display_name);
	if (options.video_mode == "copy" || (ext != "cin" && ext != "roq")) {
		if (!copy_or_write_input(input, target_path, &err, options.overwrite)) {
			return fail_result(err);
		}
		result.ok = true;
		result.output_paths.push_back(target_path);
		if (ext != "cin" && ext != "roq") {
			const QString meta_path = PakFu::Conversion::change_file_extension(target_path, "txt");
			const QString meta = QString("File: %1\nType: video\nConversion: copied source; no built-in decoder for this format.\nBytes: %2\n")
			                       .arg(input.display_name)
			                       .arg(payload_size_for(input, source_bytes));
			if (PakFu::Conversion::write_bytes_file(meta_path, meta.toUtf8(), nullptr, options.overwrite)) {
				result.output_paths.push_back(meta_path);
			}
		}
		return result;
	}

	if (source_path.isEmpty()) {
		return fail_result(QString("CIN/ROQ frame export requires a materialized source file: %1").arg(input.display_name));
	}
	QString open_err;
	std::unique_ptr<CinematicDecoder> decoder = open_cinematic_file(source_path, &open_err);
	if (!decoder) {
		return fail_result(open_err.isEmpty() ? QString("Only CIN/ROQ frame export is supported for %1.").arg(input.display_name) : open_err);
	}

	const QFileInfo target_info(target_path);
	const QString frame_root = QDir(target_info.absolutePath()).filePath(target_info.completeBaseName() + "_frames");
	if (!options.overwrite && QFileInfo::exists(frame_root)) {
		return fail_result(QString("Output already exists: %1").arg(frame_root));
	}
	if (!QDir().mkpath(frame_root)) {
		return fail_result(QString("Unable to create frame output folder: %1").arg(frame_root));
	}

	const QString image_ext = (options.video_mode == "frames_jpg") ? "jpg" : "png";
	const int frame_step = std::max(1, options.video_frame_step);
	QByteArray pcm_audio;
	int decoded_frames = 0;
	int written_frames = 0;
	CinematicFrame frame;
	QString decode_err;
	while (decoder->decode_next(&frame, &decode_err)) {
		if ((decoded_frames % frame_step) == 0) {
			const QString frame_name = QString("frame_%1.%2").arg(decoded_frames, 6, 10, QLatin1Char('0')).arg(image_ext);
			const QString frame_path = QDir(frame_root).filePath(frame_name);
			const QByteArray fmt = image_ext.toUpper().toLatin1();
			const int quality = (image_ext == "jpg") ? options.video_quality : -1;
			if (!ensure_can_write(frame_path, options.overwrite, &err) ||
			    !frame.image.save(frame_path, fmt.constData(), quality)) {
				return fail_result(QString("Unable to write video frame: %1").arg(frame_path));
			}
			result.output_paths.push_back(frame_path);
			++written_frames;
		}
		if (options.video_export_audio && !frame.audio_pcm.isEmpty()) {
			pcm_audio += frame.audio_pcm;
		}
		++decoded_frames;
	}
	if (written_frames <= 0) {
		return fail_result(decode_err.isEmpty() ? QString("No frames were decoded from: %1").arg(input.display_name) : decode_err);
	}
	if (options.video_export_audio && !pcm_audio.isEmpty()) {
		const QString audio_path = QDir(frame_root).filePath("audio.wav");
		if (!PakFu::Conversion::write_bytes_file(audio_path, pcm_to_wav_bytes(pcm_audio, decoder->info()), &err, options.overwrite)) {
			return fail_result(err);
		}
		result.output_paths.push_back(audio_path);
	}
	result.ok = true;
	return result;
}

bool extract_nested_archive(const QString& source_path, const QString& out_dir, QString* error, int* count, bool overwrite) {
	if (count) {
		*count = 0;
	}
	Archive nested;
	QString load_err;
	if (!nested.load(source_path, &load_err) || !nested.is_loaded()) {
		if (error) {
			*error = load_err.isEmpty() ? QString("Unable to open nested archive: %1").arg(source_path) : load_err;
		}
		return false;
	}
	QDir dest(out_dir);
	if (!overwrite && dest.exists()) {
		if (error) {
			*error = QString("Output directory already exists: %1").arg(out_dir);
		}
		return false;
	}
	if (!dest.exists() && !dest.mkpath(".")) {
		if (error) {
			*error = QString("Unable to create archive output directory: %1").arg(out_dir);
		}
		return false;
	}
	for (const ArchiveEntry& entry : nested.entries()) {
		const QString name = normalize_archive_entry_name(entry.name);
		if (name.isEmpty() || name.endsWith('/') || !is_safe_archive_entry_name(name)) {
			continue;
		}
		const QString out_path = dest.filePath(name);
		if (!overwrite && QFileInfo::exists(out_path)) {
			if (error) {
				*error = QString("Output already exists: %1").arg(out_path);
			}
			return false;
		}
		QString extract_err;
		if (!nested.extract_entry_to_file(name, out_path, &extract_err)) {
			if (error) {
				*error = extract_err.isEmpty() ? QString("Unable to extract nested entry: %1").arg(name) : extract_err;
			}
			return false;
		}
		if (count) {
			++(*count);
		}
	}
	return true;
}

AssetConversionResult convert_model(const AssetConversionInput& input,
                                    const AssetConversionOptions& options,
                                    const QString& source_path,
                                    QString target_path) {
	AssetConversionResult result;
	QString err;
	if (options.model_mode == "copy") {
		if (!copy_or_write_input(input, target_path, &err, options.overwrite)) {
			return fail_result(err);
		}
		result.ok = true;
		result.output_paths.push_back(target_path);
		return result;
	}
	QString load_err;
	const std::optional<LoadedModel> model = load_model_file(source_path, &load_err);
	if (!model.has_value()) {
		return fail_result(load_err.isEmpty() ? QString("Unable to decode model: %1").arg(input.display_name) : load_err);
	}
	if (options.model_mode == "summary") {
		target_path = PakFu::Conversion::change_file_extension(target_path, "txt");
		if (!PakFu::Conversion::write_bytes_file(target_path, model_summary_text(*model).toUtf8(), &err, options.overwrite)) {
			return fail_result(err);
		}
	} else {
		target_path = PakFu::Conversion::change_file_extension(target_path, "obj");
		if (!write_model_obj(*model, target_path, &err, options.overwrite)) {
			return fail_result(err);
		}
	}
	result.ok = true;
	result.output_paths.push_back(target_path);
	return result;
}

AssetConversionResult convert_map(const AssetConversionInput& input,
                                  const AssetConversionOptions& options,
                                  const QByteArray& source_bytes,
                                  const QString& source_path,
                                  QString target_path) {
	AssetConversionResult result;
	QString err;
	const QString ext = PakFu::Conversion::file_ext_lower(input.display_name);
	if (options.map_mode == "copy") {
		(void)source_path;
		if (!copy_or_write_input(input, target_path, &err, options.overwrite)) {
			return fail_result(err);
		}
		result.ok = true;
		result.output_paths.push_back(target_path);
		return result;
	}
	if (options.map_mode == "preview" && ext == "bsp") {
		const BspPreviewResult preview =
		  render_bsp_preview_bytes(source_bytes, input.display_name, BspPreviewStyle::Lightmapped, options.map_preview_size);
		if (!preview.ok()) {
			return fail_result(preview.error.isEmpty() ? QString("Unable to render map preview: %1").arg(input.display_name) : preview.error);
		}
		target_path = PakFu::Conversion::change_file_extension(target_path, "png");
		if (!ensure_can_write(target_path, options.overwrite, &err) || !preview.image.save(target_path, "PNG")) {
			return fail_result(err.isEmpty() ? QString("Unable to write map preview: %1").arg(target_path) : err);
		}
		result.ok = true;
		result.output_paths.push_back(target_path);
		return result;
	}
	if (options.map_mode == "decompile" && ext == "bsp") {
		BspDecompileOptions bsp_options;
		bsp_options.mode = options.bsp_decompile_mode.isEmpty() ? "best" : options.bsp_decompile_mode;
		bsp_options.hull = options.bsp_hull;
		QString map_text;
		if (!decompile_bsp_to_map_bytes(source_bytes, input.display_name, bsp_options, &map_text, &err)) {
			return fail_result(err);
		}
		target_path = PakFu::Conversion::change_file_extension(target_path, "map");
		if (!PakFu::Conversion::write_bytes_file(target_path, map_text.toUtf8(), &err, options.overwrite)) {
			return fail_result(err);
		}
		result.ok = true;
		result.output_paths.push_back(target_path);
		return result;
	}
	if (options.map_mode == "decompile" && ext == "map") {
		target_path = PakFu::Conversion::change_file_extension(target_path, "map");
		if (!PakFu::Conversion::write_bytes_file(target_path, source_bytes, &err, options.overwrite)) {
			return fail_result(err);
		}
		result.ok = true;
		result.output_paths.push_back(target_path);
		return result;
	}

	target_path = PakFu::Conversion::change_file_extension(target_path, "txt");
	if (!PakFu::Conversion::write_bytes_file(target_path, map_summary_text(source_bytes, input.display_name).toUtf8(), &err, options.overwrite)) {
		return fail_result(err);
	}
	result.ok = true;
	result.output_paths.push_back(target_path);
	return result;
}

qint16 read_i16_le(const QByteArray& bytes, int offset) {
	if (offset < 0 || offset + 2 > bytes.size()) {
		return 0;
	}
	const auto lo = static_cast<quint8>(bytes[offset + 0]);
	const auto hi = static_cast<quint8>(bytes[offset + 1]);
	return static_cast<qint16>(static_cast<quint16>(lo | (hi << 8)));
}

quint16 read_u16_le(const QByteArray& bytes, int offset) {
	return static_cast<quint16>(read_i16_le(bytes, offset));
}

QString wad_name8(const QByteArray& bytes, int offset) {
	if (offset < 0 || offset + 8 > bytes.size()) {
		return "-";
	}
	QByteArray raw = bytes.mid(offset, 8);
	const int nul = raw.indexOf('\0');
	if (nul >= 0) {
		raw.truncate(nul);
	}
	return QString::fromLatin1(raw).trimmed();
}

QString udmf_string(QString text) {
	text.replace('\\', "\\\\");
	text.replace('"', "\\\"");
	return "\"" + text + "\"";
}

QString doom_lumps_to_udmf(const QString& marker, const QHash<QString, QByteArray>& lumps) {
	// Behavior references: DoomWiki map-format documentation and Omgifol's Doom lump handling conventions.
	const bool hexen = lumps.contains("BEHAVIOR");
	const QByteArray vertexes = lumps.value("VERTEXES");
	const QByteArray sectors = lumps.value("SECTORS");
	const QByteArray sidedefs = lumps.value("SIDEDEFS");
	const QByteArray linedefs = lumps.value("LINEDEFS");
	const QByteArray things = lumps.value("THINGS");

	QString text;
	QTextStream s(&text);
	s << "// PakFu Doom WAD map export\n";
	s << "// Map marker: " << marker << "\n";
	s << "// Attribution: UDMF/TEXTMAP conversion follows Doom map format documentation at https://doomwiki.org/wiki/Map_format and Omgifol's Doom lump handling conventions at https://github.com/devinacker/omgifol\n";
	s << "namespace = " << udmf_string(hexen ? "ZDoom" : "Doom") << ";\n\n";

	for (int i = 0; i + 3 < vertexes.size(); i += 4) {
		s << "vertex {\n";
		s << "  x = " << read_i16_le(vertexes, i + 0) << ";\n";
		s << "  y = " << read_i16_le(vertexes, i + 2) << ";\n";
		s << "}\n";
	}
	for (int i = 0; i + 25 < sectors.size(); i += 26) {
		s << "sector {\n";
		s << "  heightfloor = " << read_i16_le(sectors, i + 0) << ";\n";
		s << "  heightceiling = " << read_i16_le(sectors, i + 2) << ";\n";
		s << "  texturefloor = " << udmf_string(wad_name8(sectors, i + 4)) << ";\n";
		s << "  textureceiling = " << udmf_string(wad_name8(sectors, i + 12)) << ";\n";
		s << "  lightlevel = " << read_i16_le(sectors, i + 20) << ";\n";
		s << "  special = " << read_i16_le(sectors, i + 22) << ";\n";
		s << "  id = " << read_i16_le(sectors, i + 24) << ";\n";
		s << "}\n";
	}
	for (int i = 0; i + 29 < sidedefs.size(); i += 30) {
		s << "sidedef {\n";
		s << "  offsetx = " << read_i16_le(sidedefs, i + 0) << ";\n";
		s << "  offsety = " << read_i16_le(sidedefs, i + 2) << ";\n";
		s << "  texturetop = " << udmf_string(wad_name8(sidedefs, i + 4)) << ";\n";
		s << "  texturebottom = " << udmf_string(wad_name8(sidedefs, i + 12)) << ";\n";
		s << "  texturemiddle = " << udmf_string(wad_name8(sidedefs, i + 20)) << ";\n";
		s << "  sector = " << read_u16_le(sidedefs, i + 28) << ";\n";
		s << "}\n";
	}
	const int linedef_stride = hexen ? 16 : 14;
	for (int i = 0; i + linedef_stride - 1 < linedefs.size(); i += linedef_stride) {
		s << "linedef {\n";
		s << "  v1 = " << read_u16_le(linedefs, i + 0) << ";\n";
		s << "  v2 = " << read_u16_le(linedefs, i + 2) << ";\n";
		s << "  flags = " << read_u16_le(linedefs, i + 4) << ";\n";
		s << "  special = " << read_u16_le(linedefs, i + 6) << ";\n";
		if (hexen) {
			for (int arg = 0; arg < 5; ++arg) {
				s << "  arg" << arg << " = " << static_cast<int>(static_cast<quint8>(linedefs[i + 7 + arg])) << ";\n";
			}
			s << "  sidefront = " << read_u16_le(linedefs, i + 12) << ";\n";
			s << "  sideback = " << read_u16_le(linedefs, i + 14) << ";\n";
		} else {
			s << "  id = " << read_u16_le(linedefs, i + 8) << ";\n";
			s << "  sidefront = " << read_u16_le(linedefs, i + 10) << ";\n";
			s << "  sideback = " << read_u16_le(linedefs, i + 12) << ";\n";
		}
		s << "}\n";
	}
	const int thing_stride = hexen ? 20 : 10;
	for (int i = 0; i + thing_stride - 1 < things.size(); i += thing_stride) {
		s << "thing {\n";
		if (hexen) {
			s << "  id = " << read_i16_le(things, i + 0) << ";\n";
			s << "  x = " << read_i16_le(things, i + 2) << ";\n";
			s << "  y = " << read_i16_le(things, i + 4) << ";\n";
			s << "  height = " << read_i16_le(things, i + 6) << ";\n";
			s << "  angle = " << read_i16_le(things, i + 8) << ";\n";
			s << "  type = " << read_i16_le(things, i + 10) << ";\n";
			s << "  flags = " << read_i16_le(things, i + 12) << ";\n";
			s << "  special = " << static_cast<int>(static_cast<quint8>(things[i + 14])) << ";\n";
			for (int arg = 0; arg < 5; ++arg) {
				s << "  arg" << arg << " = " << static_cast<int>(static_cast<quint8>(things[i + 15 + arg])) << ";\n";
			}
		} else {
			s << "  x = " << read_i16_le(things, i + 0) << ";\n";
			s << "  y = " << read_i16_le(things, i + 2) << ";\n";
			s << "  angle = " << read_i16_le(things, i + 4) << ";\n";
			s << "  type = " << read_i16_le(things, i + 6) << ";\n";
			s << "  flags = " << read_i16_le(things, i + 8) << ";\n";
		}
		s << "}\n";
	}
	return text;
}
}  // namespace

namespace PakFu::Conversion {

QString file_ext_lower(const QString& name) {
	const QString lower = name.toLower();
	const int dot = lower.lastIndexOf('.');
	return dot >= 0 ? lower.mid(dot + 1) : QString();
}

QString change_file_extension(const QString& path, const QString& new_ext) {
	const QFileInfo info(path);
	QString ext = new_ext.trimmed().toLower();
	if (ext.startsWith('.')) {
		ext.remove(0, 1);
	}
	if (ext.isEmpty()) {
		return path;
	}
	const QString base = info.completeBaseName().isEmpty() ? info.fileName() : info.completeBaseName();
	return QDir(info.absolutePath()).filePath(base + "." + ext);
}

AssetCategory classify_file_name(const QString& file_name) {
	if (is_archive_name(file_name)) {
		return AssetCategory::Archive;
	}
	if (is_video_name(file_name)) {
		return AssetCategory::Video;
	}
	if (is_sound_name(file_name)) {
		return AssetCategory::Sound;
	}
	if (is_image_name(file_name)) {
		return AssetCategory::Image;
	}
	if (is_model_name(file_name)) {
		return AssetCategory::Model;
	}
	if (is_map_name(file_name)) {
		return AssetCategory::Map;
	}
	if (is_text_name(file_name)) {
		return AssetCategory::Text;
	}
	return AssetCategory::Other;
}

QString category_folder_name(AssetCategory category) {
	switch (category) {
		case AssetCategory::Image:
			return "images";
		case AssetCategory::Video:
			return "video";
		case AssetCategory::Archive:
			return "archives";
		case AssetCategory::Model:
			return "models";
		case AssetCategory::Sound:
			return "sound";
		case AssetCategory::Map:
			return "maps";
		case AssetCategory::Text:
			return "text";
		case AssetCategory::Other:
		default:
			return "other";
	}
}

ConvertKind parse_convert_kind(const QString& text, ConvertKind fallback) {
	const QString key = text.trimmed().toLower();
	if (key.isEmpty() || key == "auto") {
		return ConvertKind::Auto;
	}
	if (key == "image" || key == "images") {
		return ConvertKind::Image;
	}
	if (key == "sound" || key == "audio") {
		return ConvertKind::Sound;
	}
	if (key == "video") {
		return ConvertKind::Video;
	}
	if (key == "map" || key == "maps") {
		return ConvertKind::Map;
	}
	if (key == "archive" || key == "archives") {
		return ConvertKind::Archive;
	}
	if (key == "model" || key == "models") {
		return ConvertKind::Model;
	}
	if (key == "text") {
		return ConvertKind::Text;
	}
	if (key == "other") {
		return ConvertKind::Other;
	}
	return fallback;
}

bool category_matches_kind(AssetCategory category, ConvertKind kind) {
	switch (kind) {
		case ConvertKind::Auto:
			return category != AssetCategory::Other;
		case ConvertKind::Image:
			return category == AssetCategory::Image;
		case ConvertKind::Sound:
			return category == AssetCategory::Sound;
		case ConvertKind::Video:
			return category == AssetCategory::Video;
		case ConvertKind::Map:
			return category == AssetCategory::Map;
		case ConvertKind::Archive:
			return category == AssetCategory::Archive;
		case ConvertKind::Model:
			return category == AssetCategory::Model;
		case ConvertKind::Text:
			return category == AssetCategory::Text;
		case ConvertKind::Other:
			return category == AssetCategory::Other;
	}
	return false;
}

bool looks_like_text(const QByteArray& bytes) {
	if (bytes.isEmpty()) {
		return true;
	}
	int printable = 0;
	int control = 0;
	for (const char c : bytes) {
		const unsigned char u = static_cast<unsigned char>(c);
		if (u == 0) {
			return false;
		}
		if (u == '\n' || u == '\r' || u == '\t' || (u >= 32 && u < 127)) {
			++printable;
		} else if (u < 32) {
			++control;
		}
	}
	const int total = bytes.size();
	return total <= 0 || ((printable * 100) / total >= 85 && (control * 100) / total < 5);
}

bool write_bytes_file(const QString& path, const QByteArray& bytes, QString* error, bool overwrite) {
	if (!ensure_can_write(path, overwrite, error)) {
		return false;
	}
	QSaveFile out(path);
	if (!out.open(QIODevice::WriteOnly)) {
		if (error) {
			*error = QString("Unable to open output file: %1").arg(path);
		}
		return false;
	}
	if (out.write(bytes) != bytes.size()) {
		if (error) {
			*error = QString("Unable to write output file: %1").arg(path);
		}
		return false;
	}
	if (!out.commit()) {
		if (error) {
			*error = QString("Unable to finalize output file: %1").arg(path);
		}
		return false;
	}
	return true;
}

bool copy_file_stream(const QString& source_path, const QString& dest_path, QString* error, bool overwrite) {
	if (!ensure_can_write(dest_path, overwrite, error)) {
		return false;
	}
	QFile in(source_path);
	if (!in.open(QIODevice::ReadOnly)) {
		if (error) {
			*error = QString("Unable to open source file: %1").arg(source_path);
		}
		return false;
	}
	QSaveFile out(dest_path);
	if (!out.open(QIODevice::WriteOnly)) {
		if (error) {
			*error = QString("Unable to open output file: %1").arg(dest_path);
		}
		return false;
	}
	QByteArray buffer;
	buffer.resize(1024 * 1024);
	while (!in.atEnd()) {
		const qint64 n = in.read(buffer.data(), buffer.size());
		if (n < 0 || out.write(buffer.constData(), n) != n) {
			if (error) {
				*error = QString("Unable to copy file: %1").arg(source_path);
			}
			return false;
		}
	}
	if (!out.commit()) {
		if (error) {
			*error = QString("Unable to finalize output file: %1").arg(dest_path);
		}
		return false;
	}
	return true;
}

QByteArray normalize_text_bytes(const QByteArray& in, const QString& newline_mode) {
	QString text = QString::fromUtf8(in);
	if (text.contains(QChar::ReplacementCharacter)) {
		text = QString::fromLatin1(in);
	}
	if (newline_mode == "lf") {
		text.replace("\r\n", "\n");
		text.replace('\r', '\n');
	} else if (newline_mode == "crlf") {
		text.replace("\r\n", "\n");
		text.replace('\r', '\n');
		text.replace("\n", "\r\n");
	}
	return text.toUtf8();
}

AssetConversionResult convert_asset_file(const AssetConversionInput& input,
                                         const AssetConversionOptions& options,
                                         const Palettes::PaletteSet& palettes) {
	if (options.output_dir.trimmed().isEmpty()) {
		return fail_result("Conversion output directory is empty.");
	}

	const QString display = input.display_name.isEmpty() ? QFileInfo(input.source_path).fileName() : input.display_name;
	AssetConversionInput resolved = input;
	resolved.display_name = display;
	const AssetCategory category = classify_file_name(display);
	if (!category_matches_kind(category, options.kind)) {
		return skipped_result(QString("Skipped by conversion kind: %1").arg(display));
	}

	QString err;
	QByteArray source_bytes;
	bool source_bytes_loaded = false;
	auto load_source_bytes = [&]() -> bool {
		if (source_bytes_loaded) {
			return true;
		}
		if (!read_input_bytes(resolved, &source_bytes, &err)) {
			return false;
		}
		source_bytes_loaded = true;
		return true;
	};

	const QString target_path = output_path_for(resolved, options, category);

	if (category == AssetCategory::Image) {
		if (!load_source_bytes()) {
			return fail_result(err);
		}
		return convert_image(resolved, options, palettes, source_bytes, target_path);
	}
	if (category == AssetCategory::Sound) {
		const QString ext = file_ext_lower(display);
		if (options.sound_mode != "copy" && (is_idwav_file_name(display) || ext == "wav")) {
			if (!load_source_bytes()) {
				return fail_result(err);
			}
		}
		return convert_sound(resolved, options, source_bytes, resolved.source_path, target_path);
	}
	if (category == AssetCategory::Video) {
		return convert_video(resolved, options, source_bytes, resolved.source_path, target_path);
	}
	if (category == AssetCategory::Archive) {
		AssetConversionResult result;
		if (options.archive_mode == "copy") {
			if (!copy_or_write_input(resolved, target_path, &err, options.overwrite)) {
				return fail_result(err);
			}
			result.output_paths.push_back(target_path);
		} else {
			const QFileInfo info(target_path);
			const QString unpack_dir = QDir(info.absolutePath()).filePath(info.completeBaseName());
			int extracted = 0;
			if (!extract_nested_archive(resolved.source_path, unpack_dir, &err, &extracted, options.overwrite)) {
				return fail_result(err);
			}
			result.output_paths.push_back(unpack_dir);
			result.message = QString("Extracted %1 file(s)").arg(extracted);
		}
		result.ok = true;
		return result;
	}
	if (category == AssetCategory::Model) {
		return convert_model(resolved, options, resolved.source_path, target_path);
	}
	if (category == AssetCategory::Map) {
		if (options.map_mode != "copy") {
			if (!load_source_bytes()) {
				return fail_result(err);
			}
		}
		return convert_map(resolved, options, source_bytes, resolved.source_path, target_path);
	}
	if (category == AssetCategory::Text) {
		AssetConversionResult result;
		if (options.text_mode == "copy") {
			if (!copy_or_write_input(resolved, target_path, &err, options.overwrite)) {
				return fail_result(err);
			}
		} else {
			if (!load_source_bytes()) {
				return fail_result(err);
			}
			if (!looks_like_text(source_bytes)) {
				return skipped_result(QString("Skipped non-text payload: %1").arg(display));
			}
			if (!write_bytes_file(target_path, normalize_text_bytes(source_bytes, options.text_newlines), &err, options.overwrite)) {
				return fail_result(err);
			}
		}
		result.ok = true;
		result.output_paths.push_back(target_path);
		return result;
	}
	if (!options.copy_other) {
		return skipped_result(QString("Unsupported asset copy disabled: %1").arg(display));
	}
	AssetConversionResult result;
	if (!copy_or_write_input(resolved, target_path, &err, options.overwrite)) {
		return fail_result(err);
	}
	result.ok = true;
	result.output_paths.push_back(target_path);
	return result;
}

QVector<DoomMapGroup> discover_doom_map_groups(const Archive& archive) {
	QVector<DoomMapGroup> groups;
	const QVector<ArchiveEntry>& entries = archive.entries();
	for (int i = 0; i < entries.size(); ++i) {
		const QString marker = canonical_doom_lump_name(entries[i].name);
		if (!is_doom_map_marker_name(marker)) {
			continue;
		}
		DoomMapGroup group;
		group.marker = marker;
		group.marker_index = i;
		for (int j = i + 1; j < entries.size(); ++j) {
			const QString lname = canonical_doom_lump_name(entries[j].name);
			if (is_doom_map_marker_name(lname)) {
				break;
			}
			if (is_doom_map_lump_name(lname)) {
				group.lump_indexes.push_back(j);
			}
		}
		if (!group.lump_indexes.isEmpty()) {
			groups.push_back(std::move(group));
		}
	}
	return groups;
}

AssetConversionResult convert_doom_map_group(const Archive& archive,
                                             const DoomMapGroup& group,
                                             const QString& output_dir,
                                             bool overwrite) {
	if (group.marker.isEmpty() || group.marker_index < 0) {
		return fail_result("Invalid Doom map group.");
	}
	QHash<QString, QByteArray> lumps;
	for (int idx : group.lump_indexes) {
		if (idx < 0 || idx >= archive.entries().size()) {
			continue;
		}
		const QString canonical = canonical_doom_lump_name(archive.entries()[idx].name);
		if (lumps.contains(canonical)) {
			continue;
		}
		QByteArray bytes;
		QString read_err;
		if (!archive.read_entry_bytes(archive.entries()[idx].name, &bytes, &read_err, kMetadataReadLimit)) {
			return fail_result(read_err.isEmpty() ? QString("Unable to read Doom map lump: %1").arg(archive.entries()[idx].name) : read_err);
		}
		lumps.insert(canonical, std::move(bytes));
	}

	QString out_text;
	if (lumps.contains("TEXTMAP")) {
		out_text = QString::fromUtf8(lumps.value("TEXTMAP"));
		out_text.prepend(QString("// PakFu Doom UDMF export\n// Map marker: %1\n// Attribution: Doom map format documentation https://doomwiki.org/wiki/Map_format and Omgifol https://github.com/devinacker/omgifol\n")
		                   .arg(group.marker));
	} else {
		out_text = doom_lumps_to_udmf(group.marker, lumps);
	}

	const QString dest = QDir(output_dir).filePath(group.marker.toLower() + ".map");
	QString err;
	if (!write_bytes_file(dest, out_text.toUtf8(), &err, overwrite)) {
		return fail_result(err);
	}
	AssetConversionResult result;
	result.ok = true;
	result.output_paths.push_back(dest);
	return result;
}

}  // namespace PakFu::Conversion
