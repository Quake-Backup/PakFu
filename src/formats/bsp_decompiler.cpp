#include "formats/bsp_decompiler.h"

#include <cmath>

#include <QFileInfo>
#include <QTextStream>
#include <QVector3D>

#include "formats/bsp_preview.h"

namespace {
constexpr int kQ1LumpCount = 15;
constexpr int kQ2LumpCount = 19;
constexpr int kQ3LumpCount = 17;
constexpr int kFakk2LumpCount = 20;
constexpr int kEf2LumpCount = 30;
constexpr int kMaxEntityLumpBytes = 16 * 1024 * 1024;

QString bsp_family_name(BspFamily family) {
	switch (family) {
		case BspFamily::Quake1:
			return "Quake/Hexen II BSP";
		case BspFamily::Quake2:
			return "Quake II BSP";
		case BspFamily::Heretic2:
			return "Heretic II BSP";
		case BspFamily::Quake3:
			return "Quake III BSP";
		case BspFamily::Unknown:
		default:
			return "unknown BSP";
	}
}

QString decompiler_lineage(BspFamily family) {
	switch (family) {
		case BspFamily::Quake1:
		case BspFamily::Quake2:
		case BspFamily::Heretic2:
			// Behavior reference: ericw-tools bsputil --decompile (GPLv2+).
			return "Quake-family BSP decompile behavior follows ericw-tools bsputil --decompile conventions (GPLv2+): https://ericw-tools.readthedocs.io/en/latest/bsputil.html";
		case BspFamily::Quake3:
			// Behavior reference: NetRadiant-Custom/Q3Map2 map/map_bp conversion (GPL-family).
			return "Quake III BSP decompile behavior follows NetRadiant-Custom/Q3Map2 -convert -format map/map_bp conventions (GPL-family): https://github.com/Garux/netradiant-custom";
		case BspFamily::Unknown:
		default:
			return "BSP decompile behavior uses PakFu's parsed preview mesh when the BSP family is not recognized.";
	}
}

int read_i32_le(const QByteArray& bytes, int offset, bool* ok = nullptr) {
	if (ok) {
		*ok = false;
	}
	if (offset < 0 || offset + 4 > bytes.size()) {
		return 0;
	}
	const auto* p = reinterpret_cast<const uchar*>(bytes.constData() + offset);
	const quint32 value = static_cast<quint32>(p[0]) |
	                      (static_cast<quint32>(p[1]) << 8u) |
	                      (static_cast<quint32>(p[2]) << 16u) |
	                      (static_cast<quint32>(p[3]) << 24u);
	if (ok) {
		*ok = true;
	}
	return static_cast<int>(value);
}

QString entity_lump_from_table(const QByteArray& bytes, int table_offset, int lump_count, QString* note) {
	if (table_offset < 0 || lump_count <= 0 || table_offset + lump_count * 8 > bytes.size()) {
		if (note) {
			*note = "BSP lump table is out of bounds.";
		}
		return {};
	}
	bool ok_off = false;
	bool ok_len = false;
	const int offset = read_i32_le(bytes, table_offset, &ok_off);
	const int length = read_i32_le(bytes, table_offset + 4, &ok_len);
	const qint64 end = static_cast<qint64>(offset) + static_cast<qint64>(length);
	if (!ok_off || !ok_len || offset < 0 || length <= 0 ||
	    length > kMaxEntityLumpBytes || end > bytes.size()) {
		if (note) {
			*note = "BSP entity lump is empty or out of bounds.";
		}
		return {};
	}
	QByteArray lump = bytes.mid(offset, length);
	while (!lump.isEmpty() && lump.endsWith('\0')) {
		lump.chop(1);
	}
	QString text = QString::fromUtf8(lump);
	if (text.contains(QChar::ReplacementCharacter)) {
		text = QString::fromLatin1(lump);
	}
	text = text.trimmed();
	if (text.isEmpty()) {
		if (note) {
			*note = "BSP entity lump contains no text.";
		}
		return {};
	}
	if (!text.contains('{') && !text.contains("classname", Qt::CaseInsensitive)) {
		if (note) {
			*note = "BSP entity lump did not look like MAP entity text.";
		}
		return {};
	}
	return text;
}

QString extract_entity_lump_text(const QByteArray& bytes, QString* note) {
	if (note) {
		note->clear();
	}
	if (bytes.size() < 4 + kQ1LumpCount * 8) {
		if (note) {
			*note = "BSP is too small to contain an entity lump.";
		}
		return {};
	}

	const QString magic = QString::fromLatin1(bytes.constData(), 4);
	bool ok_version = false;
	const int modern_version = read_i32_le(bytes, 4, &ok_version);
	auto from_modern = [&](int lump_count, int table_offset = 8) {
		return entity_lump_from_table(bytes, table_offset, lump_count, note);
	};

	if (ok_version) {
		if (magic == "IBSP") {
			if (modern_version == 29 || modern_version == 30) {
				return from_modern(kQ1LumpCount);
			}
			if (modern_version == 38 || modern_version == 41) {
				return from_modern(kQ2LumpCount);
			}
			if (modern_version == 46 || modern_version == 47) {
				return from_modern(kQ3LumpCount);
			}
		}
		if (magic == "QBSP" && modern_version == 38) {
			return from_modern(kQ2LumpCount);
		}
		if ((magic == "RBSP" || magic == "FBSP") && modern_version == 1) {
			return from_modern(kQ3LumpCount);
		}
		if (magic == "FAKK" && (modern_version == 12 || modern_version == 42)) {
			return from_modern(kFakk2LumpCount, modern_version == 42 ? 12 : 8);
		}
		if ((magic == "FAKK" && modern_version == 19) || (magic == "EF2!" && modern_version == 20)) {
			return from_modern(kEf2LumpCount);
		}
		if (magic == "BSP2" || magic == "2PSB" || magic == "Q1BS") {
			return from_modern(kQ1LumpCount);
		}
	}

	bool ok_legacy = false;
	const int legacy_version = read_i32_le(bytes, 0, &ok_legacy);
	if (ok_legacy && (legacy_version == 27 || legacy_version == 28 || legacy_version == 29 || legacy_version == 30)) {
		return entity_lump_from_table(bytes, 4, kQ1LumpCount, note);
	}
	if (note && note->isEmpty()) {
		*note = "Unsupported BSP header for entity lump extraction.";
	}
	return {};
}

QString sanitized_texture_name(QString texture) {
	texture = texture.trimmed();
	texture.replace('\\', '/');
	while (texture.startsWith('/')) {
		texture.remove(0, 1);
	}
	texture.replace(' ', '_');
	if (texture.isEmpty()) {
		texture = "textures/pakfu/decompiled";
	}
	return texture;
}

QString map_float(float value) {
	if (!std::isfinite(value)) {
		return "0";
	}
	if (std::fabs(value) < 0.0005f) {
		value = 0.0f;
	}
	return QString::number(static_cast<double>(value), 'f', 3);
}

QString map_point(const QVector3D& p) {
	return QString("( %1 %2 %3 )").arg(map_float(p.x()), map_float(p.y()), map_float(p.z()));
}

void write_plane(QTextStream& s, const QVector3D& a, const QVector3D& b, const QVector3D& c, const QString& texture) {
	s << "  " << map_point(a) << " " << map_point(b) << " " << map_point(c)
	  << " " << texture << " 0 0 0 1 1\n";
}

bool write_triangle_prism(QTextStream& s,
                          const QVector3D& p0,
                          const QVector3D& p1,
                          const QVector3D& p2,
                          const QString& texture) {
	QVector3D normal = QVector3D::crossProduct(p1 - p0, p2 - p0);
	const float len = normal.length();
	if (len <= 0.0001f || !std::isfinite(len)) {
		return false;
	}
	normal /= len;
	const QVector3D offset = normal * 1.0f;
	const QVector3D p0b = p0 - offset;
	const QVector3D p1b = p1 - offset;
	const QVector3D p2b = p2 - offset;

	s << " {\n";
	write_plane(s, p0, p1, p2, texture);
	write_plane(s, p2b, p1b, p0b, texture);
	write_plane(s, p0, p0b, p1b, texture);
	write_plane(s, p1, p1b, p2b, texture);
	write_plane(s, p2, p2b, p0b, texture);
	s << " }\n";
	return true;
}
}  // namespace

bool decompile_bsp_to_map_bytes(const QByteArray& bytes,
                                const QString& file_name,
                                const BspDecompileOptions& options,
                                QString* out_map_text,
                                QString* error) {
	if (error) {
		error->clear();
	}
	if (out_map_text) {
		out_map_text->clear();
	}
	if (bytes.isEmpty()) {
		if (error) {
			*error = "BSP payload is empty.";
		}
		return false;
	}

	QString family_err;
	const BspFamily family = bsp_family_bytes(bytes, &family_err);

	BspMesh mesh;
	QString mesh_err;
	const bool want_entities_only = options.mode.compare("entities", Qt::CaseInsensitive) == 0;
	QString entity_note;
	const QString entity_text = extract_entity_lump_text(bytes, &entity_note);
	if (!want_entities_only && !load_bsp_mesh_bytes(bytes, file_name, &mesh, &mesh_err, false)) {
		if (error) {
			*error = mesh_err.isEmpty() ? "Unable to parse BSP draw geometry for MAP decompile." : mesh_err;
		}
		return false;
	}

	QString text;
	QTextStream s(&text);
	s << "// PakFu BSP to MAP export\n";
	s << "// Source file: " << QFileInfo(file_name).fileName() << "\n";
	s << "// Family: " << bsp_family_name(family) << "\n";
	s << "// Mode: " << (options.mode.isEmpty() ? "best" : options.mode);
	if (options.mode.compare("hull", Qt::CaseInsensitive) == 0) {
		s << " (hull " << options.hull << ")";
	}
	s << "\n";
	s << "// Attribution: " << decompiler_lineage(family) << "\n";
	s << "// Note: compiled BSPs do not preserve original editor brushes reliably; PakFu writes best-effort convex triangle brushes from parsed draw geometry.\n";
	if (!family_err.isEmpty() && family == BspFamily::Unknown) {
		s << "// Family parser note: " << family_err << "\n";
	}
	if (!mesh_err.isEmpty()) {
		s << "// Mesh parser note: " << mesh_err << "\n";
	}
	if (!entity_note.isEmpty()) {
		s << "// Entity parser note: " << entity_note << "\n";
	}
	if (want_entities_only && !entity_text.isEmpty()) {
		s << entity_text << "\n";
		if (out_map_text) {
			*out_map_text = text;
		}
		return true;
	}
	s << "{\n";
	s << "\"classname\" \"worldspawn\"\n";
	s << "\"_pakfu_decompile_family\" \"" << bsp_family_name(family) << "\"\n";
	s << "\"_pakfu_decompile_mode\" \"" << (options.mode.isEmpty() ? "best" : options.mode) << "\"\n";

	if (!want_entities_only) {
		int brush_count = 0;
		for (const BspMeshSurface& surface : mesh.surfaces) {
			const QString texture = sanitized_texture_name(surface.texture);
			const int first = qMax(0, surface.first_index);
			const int end = qMin(mesh.indices.size(), surface.first_index + surface.index_count);
			for (int i = first; i + 2 < end; i += 3) {
				const int i0 = static_cast<int>(mesh.indices[i + 0]);
				const int i1 = static_cast<int>(mesh.indices[i + 1]);
				const int i2 = static_cast<int>(mesh.indices[i + 2]);
				if (i0 < 0 || i1 < 0 || i2 < 0 ||
				    i0 >= mesh.vertices.size() || i1 >= mesh.vertices.size() || i2 >= mesh.vertices.size()) {
					continue;
				}
				if (write_triangle_prism(s, mesh.vertices[i0].pos, mesh.vertices[i1].pos, mesh.vertices[i2].pos, texture)) {
					++brush_count;
				}
			}
		}
		s << "// Brushes written: " << brush_count << "\n";
	} else {
		s << "// Entity-only mode requested, but no preserved entity lump was available; worldspawn metadata is emitted.\n";
	}

	s << "}\n";

	if (out_map_text) {
		*out_map_text = text;
	}
	return true;
}
