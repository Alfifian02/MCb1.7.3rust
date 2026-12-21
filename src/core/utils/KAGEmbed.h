//---------------------------------------------------------------------------
// KAGEmbed.h -- penyusun ulang baris untuk tag [emb] (dipisah dari KAGParser.cpp agar bisa diuji di host)  [k2-S20]
//---------------------------------------------------------------------------
#ifndef KAGEmbedH
#define KAGEmbedH

#include "tjsCommHead.h"
#include "tjsString.h"

namespace KAGEmbed {

// Menyisipkan `exp` ke baris `curLineStr` pada posisi tag [emb] (tagstartpos .. curPos).
//   escape          : true  -> setiap '[' di `exp` digandakan menjadi '[[' (perilaku KAG asli; teks ditampilkan apa adanya)
//                     false -> `exp` disisipkan mentah, sehingga '[...]' di dalamnya dijalankan sebagai tag
//                              (ekstensi Yuzu: [emb escape=false exp="..."])
//   appendBackslash : true bila baris harus diakhiri '\' (ldelim == 0 && !IgnoreCR pada pemanggil)
// Dengan escape=true hasilnya identik dengan kode inline lama di KAGParser.cpp.
inline ttstr Build(const tjs_char *curLineStr, tjs_int tagstartpos, tjs_int curPos,
	const ttstr &exp, bool escape, bool appendBackslash)
{
	const tjs_char *p = exp.c_str();
	tjs_int r_count = 0;
	while(*p)
	{
		if(escape && *p == TJS_W('[')) r_count++;
		p++;
		r_count++;
	}

	tjs_int curposlen = (tjs_int)TJS_strlen(curLineStr + curPos);
	tjs_int finallen = r_count + tagstartpos + curposlen;
	if(appendBackslash) finallen++;

	ttstr newbuf;
	tjs_char *d = newbuf.AllocBuffer(finallen + 1);

	TJS_strncpy_s(d, finallen + 1, curLineStr, tagstartpos);
	d += tagstartpos;

	p = exp.c_str();
	while(*p)
	{
		if(escape && *p == TJS_W('['))
		{
			*d = TJS_W('['); d++;
			*d = TJS_W('['); d++;
		}
		else
		{
			*d = *p; d++;
		}
		p++;
	}

	TJS_strcpy(d, curLineStr + curPos);

	if(appendBackslash)
	{
		d += curposlen;
		*d = TJS_W('\\'); d++;
		*d = 0;
	}

	newbuf.FixLen();
	return newbuf;
}

} // namespace KAGEmbed

#endif
