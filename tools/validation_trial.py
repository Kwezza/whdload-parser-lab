"""Generate private validation variants from the checked-out production reader."""
from pathlib import Path

out = Path("build/e1g1a")
out.mkdir(parents=True, exist_ok=True)
source = Path("src/catalogue/reader_v2.c").read_text()
wrapper = Path("benchmarks/preference_reader.c").read_text()
accessor = wrapper.split('#include "../src/catalogue/reader_v2.c"')[1]
key = "unsigned int raw_key = v2_raw_prefix(raw, raw_length);"
if source.count(key) != 2:
    raise ValueError("Review prefix transformation against updated reader")
source = source.replace(key, "raw_key = v2_raw_prefix(raw, raw_length);", 1)
source = source.replace("            " + key + "\n", "")
source = source.replace("unsigned int raw_length, payload_length, kind, variants;",
                        "unsigned int raw_key, raw_length, payload_length, kind, variants;", 1)
if source.count("raw_key = v2_raw_prefix(") != 1:
    raise ValueError("Expected one shared prefix computation")
(out / "prefix.c").write_text(source)
start = source.index("        while (index >= owner_end)")
end = source.index("        variant = variants", start)
source = source[:start] + """        /* The title pass certified every offset, header extent and
         * contiguous nonempty owner range in this immutable image.
         * Keep the poll schedule and read only the two needed fields. */
        if (index >= owner_end) {
            const unsigned char *row;
            if (title_index >= cat->info.title_count)
                return WHDF_CAT_FORMAT;
            row = titles + whdf_be32(cat->section[2] + title_index * 4UL);
            owner_raw_length = whdf_be16(row + 4);
            owner_end += whdf_be16(row + 6);
            ++title_index;
        }
""" + source[end:]
source = source.replace(", title_cursor = 0;", ";")
source = source.replace("owner_start = 0, owner_end", "owner_end")
(out / "fast.c").write_text(source + accessor)
