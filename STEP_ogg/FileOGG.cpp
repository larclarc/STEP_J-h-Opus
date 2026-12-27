#include "stdafx.h"
#include "FileOGG.h"

#include "Tag_Ogg.h"
#include "opus.h"
#include "opusfile.h"
#include "../SuperTagEditor/strcnv.h"
#include "OpusTagWriter.h"
#include <memory>
#include <io.h>
#include <share.h>

bool LoadFileOGG(FILE_INFO *pFileMP3)
{
    SetFileSpecificInfo(pFileMP3, new CTag_Ogg());
    CTag_Ogg* fileOGG = (CTag_Ogg*)GetFileSpecificInfo(pFileMP3);
    if (fileOGG->Load(GetFullPath(pFileMP3)) != ERROR_SUCCESS) {
        return false;
    }

    CString strTrackName;
    CString strArtistName;
    CString strAlbumName;
    CString strAlbumArtist;
    CString strGenre;
    CString strYear;
    CString strComment;
    CString strTrackNumber;
    CString strTrackTotal;
    CString strDiscNumber;
    CString strDiscTotal;
    CString strCopyright;
    CString strLyricist;
    CString strComposer;
    CString strSoftware;
    struct _VORBISCOMMENT_{
        TCHAR *szField;
        CString *pstrContents;
    }VC[] = {
        {_T("TITLE"),       &strTrackName}, //タイトル
        {_T("ARTIST"),      &strArtistName},//アーティスト
        {_T("ALBUM"),       &strAlbumName}, //アルバム
        {_T("ALBUMARTIST"), &strAlbumArtist}, //アルバムアーティスト
        {_T("GENRE"),       &strGenre},     //ジャンル
        {_T("DATE"),        &strYear},      //年
        {_T("COMMENT"),     &strComment},   //コメント
        {_T("TRACKNUMBER"), &strTrackNumber}, //トラック番号
        {_T("TRACKTOTAL"),  &strTrackTotal},  //トラック数
        {_T("DISCNUMBER"),  &strDiscNumber},  //ディスク番号
        {_T("DISCTOTAL"),   &strDiscTotal},   //ディスク数
        {_T("COPYRIGHT"),   &strCopyright},   //著作権
        {_T("LYRICIST"),    &strLyricist},    //作詞者
        {_T("COMPOSER"),    &strComposer},    //作曲者
        {_T("ENCODED BY"),  &strSoftware},    //ソフトウェア
        {NULL,          NULL}
    };
    int i = 0;
    while(VC[i].szField){
        fileOGG->GetComment(VC[i].szField, 0, *VC[i].pstrContents);
        i++;
    }
    SetTrackNameSI(pFileMP3, strTrackName);
    SetArtistNameSI(pFileMP3, strArtistName);
    SetAlbumNameSI(pFileMP3, strAlbumName);
    SetAlbumArtistSI(pFileMP3, strAlbumArtist);
    SetGenreSI(pFileMP3, strGenre);
    SetYearSI(pFileMP3, strYear);
    SetCommentSI(pFileMP3, strComment);
    SetTrackNumberSI(pFileMP3, strTrackNumber);
    SetTrackTotalSI(pFileMP3, strTrackTotal);
    SetDiscNumberSI(pFileMP3, strDiscNumber);
    SetDiscTotalSI(pFileMP3, strDiscTotal);
    SetCopyrightSI(pFileMP3, strCopyright);
    SetWriterSI(pFileMP3, strLyricist);
    SetComposerSI(pFileMP3, strComposer);
    SetSoftwareSI(pFileMP3, strSoftware);

#if 0
    { // 非標準タグ
        CString strDisp;
        CStringArray strArray;
        fileOGG->GetCommentNames(strArray);
        long items = 0;
        int i; for(i=0; i<strArray.GetSize(); i++)
        {
            CString strName = strArray.GetAt(i);
            CString strValue;
            CString _strValue;
            int j = 0;
            while(1)
            {
                if(!fileOGG->GetComment(strName,j++,strValue))
                {
                    break;
                }

                //標準名は除外
                if((j == 1) &&
                    (
                    !strName.Compare(_T("TITLE")) ||
                    !strName.Compare(_T("TRACKNUMBER")) ||
                    !strName.Compare(_T("ARTIST")) ||
                    !strName.Compare(_T("ALBUM")) ||
                    !strName.Compare(_T("DATE")) ||
                    !strName.Compare(_T("GENRE")) ||
                    !strName.Compare(_T("COMMENT")))
                    )
                {
                    continue;
                }
                if (strDisp.IsEmpty()) {
                } else {
                    strDisp += _T("\r\n");
                }
                strDisp += _T("[") + strName + _T("] ") + strValue;
                items++;
            }
        }
        SetOther(pFileMP3, strDisp);
    }
#endif
    SetAudioFormat(pFileMP3, fileOGG->GetAudioFormatString());
    CString strTimeString = fileOGG->GetTimeString();
    TCHAR *time = strTimeString.GetBuffer();
    //szTime = "xx:xx (xxxsec) のようになっている
    TCHAR *pszSec = _tcschr(time, _T('('));
    if(pszSec){
        pszSec++;
        TCHAR *end;
        int sec = _tcstol(pszSec, &end, 10);
        SetPlayTime(pFileMP3, sec);
    }
    strTimeString.ReleaseBuffer();
    return true;
}

bool WriteFileOGG(FILE_INFO *pFileMP3)
{
    CTag_Ogg* fileOGG = (CTag_Ogg*)GetFileSpecificInfo(pFileMP3);

    CString strTrackName = GetTrackNameSI(pFileMP3);
    CString strArtistName = GetArtistNameSI(pFileMP3);
    CString strAlbumName = GetAlbumNameSI(pFileMP3);
    CString strAlbumArtist = GetAlbumArtistSI(pFileMP3);
    CString strGenre = GetGenreSI(pFileMP3);
    CString strYear = GetYearSI(pFileMP3);
    CString strComment = GetCommentSI(pFileMP3);
    CString strTrackNumber = GetTrackNumberSI(pFileMP3);
    CString strTrackTotal = GetTrackTotalSI(pFileMP3);
    CString strDiscNumber = GetDiscNumberSI(pFileMP3);
    CString strDiscTotal = GetDiscTotalSI(pFileMP3);
    CString strCopyright = GetCopyrightSI(pFileMP3);
    CString strLyricist = GetWriterSI(pFileMP3);
    CString strComposer = GetComposerSI(pFileMP3);
    CString strSoftware = GetSoftwareSI(pFileMP3);
    struct _VORBISCOMMENT_{
        TCHAR *szField;
        CString *pstrContents;
    }VC[] = {
        {_T("TITLE"),       &strTrackName}, //タイトル
        {_T("ARTIST"),      &strArtistName},//アーティスト
        {_T("ALBUM"),       &strAlbumName}, //アルバム
        {_T("ALBUMARTIST"), &strAlbumArtist}, //アルバムアーティスト
        {_T("GENRE"),       &strGenre},     //ジャンル
        {_T("DATE"),        &strYear},      //年
        {_T("COMMENT"),     &strComment},   //コメント
        {_T("TRACKNUMBER"), &strTrackNumber}, //トラック番号
        {_T("TRACKTOTAL"),  &strTrackTotal},  //トラック数
        {_T("DISCNUMBER"),  &strDiscNumber},  //ディスク番号
        {_T("DISCTOTAL"),   &strDiscTotal},   //ディスク数
        {_T("COPYRIGHT"),   &strCopyright},   //著作権
        {_T("LYRICIST"),    &strLyricist},    //作詞者
        {_T("COMPOSER"),    &strComposer},    //作曲者
        {_T("ENCODED BY"),  &strSoftware},    //ソフトウェア
        {NULL,          NULL}
    };
    int i = 0;
    while(VC[i].szField){
        fileOGG->DelComment(VC[i].szField, 0);
        if (_tcslen(*VC[i].pstrContents) > 0) {
            fileOGG->AddComment(VC[i].szField, *VC[i].pstrContents);
        }
        //fileOGG->ReplaceComment(VC[i].szField, *VC[i].pstrContents, 0);
        i++;
    }
    if (fileOGG->Save(GetFullPath(pFileMP3)) != ERROR_SUCCESS) {
        return false;
    }
    return true;
}

namespace {

struct OpusField {
    const char* key;
    LPCTSTR (*get)(FILE_INFO*);
    void (*set)(FILE_INFO*, LPCTSTR);
};

const OpusField OpusFields[] = {
    {"TITLE", GetTrackNameSI, SetTrackNameSI},
    {"ARTIST", GetArtistNameSI, SetArtistNameSI},
    {"ALBUM", GetAlbumNameSI, SetAlbumNameSI},
    {"ALBUMARTIST", GetAlbumArtistSI, SetAlbumArtistSI},
    {"GENRE", GetGenreSI, SetGenreSI},
    {"DATE", GetYearSI, SetYearSI},
    {"COMMENT", GetCommentSI, SetCommentSI},
    {"TRACKNUMBER", GetTrackNumberSI, SetTrackNumberSI},
    {"TRACKTOTAL", GetTrackTotalSI, SetTrackTotalSI},
    {"DISCNUMBER", GetDiscNumberSI, SetDiscNumberSI},
    {"DISCTOTAL", GetDiscTotalSI, SetDiscTotalSI},
    {"COPYRIGHT", GetCopyrightSI, SetCopyrightSI},
    {"LYRICIST", GetWriterSI, SetWriterSI},
    {"COMPOSER", GetComposerSI, SetComposerSI},
    {"ENCODED BY", GetSoftwareSI, SetSoftwareSI}
};
constexpr size_t OpusFieldCount = sizeof(OpusFields) / sizeof(OpusFields[0]);

// Existing plugin cleanup deletes a CTag_Ogg pointer; its destructor is virtual.
struct OpusEditState : CTag_Ogg {
    CString saved[OpusFieldCount];
};

struct TempFile {
    TCHAR path[MAX_PATH]{};
    bool keep = false;
    ~TempFile() { if (path[0] && !keep) DeleteFile(path); }
    bool Create(LPCTSTR directory) {
        return GetTempFileName(directory, _T("sop"), 0, path) != 0;
    }
};

using ScopedOpusFile = std::unique_ptr<OggOpusFile, decltype(&op_free)>;
ScopedOpusFile OpenOpus(LPCTSTR path)
{
    std::unique_ptr<char, decltype(&free)> utf8(conv_tstr_to_utf8(path), &free);
    int err = 0;
    return ScopedOpusFile(utf8 ? op_open_file(utf8.get(), &err) : nullptr, &op_free);
}

// Never write directly to the original file. A completed and validated copy
// replaces it only after flushing to disk. Keep a recovery copy if replacement
// fails after Windows has already moved the original.
bool SaveOpusTags(LPCTSTR path, const std::vector<ste_opus::Update>& changes)
{
    if (changes.empty()) return true;
    TCHAR absolute[MAX_PATH], directory[MAX_PATH];
    LPTSTR filename = nullptr;
    DWORD length = GetFullPathName(path, MAX_PATH, absolute, &filename);
    if (!length || length >= MAX_PATH || !filename || filename <= absolute) return false;
    const DWORD attrs = GetFileAttributes(absolute);
    if (attrs == INVALID_FILE_ATTRIBUTES ||
        (attrs & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_REPARSE_POINT)))
        return false;
    size_t dirLength = filename - absolute;
    _tcsncpy_s(directory, MAX_PATH, absolute, dirLength);

    TempFile replacement;
    if (!replacement.Create(directory)) return false;
    using ScopedFile = std::unique_ptr<FILE, decltype(&fclose)>;
    ScopedFile source(_tfsopen(absolute, _T("rb"), _SH_DENYWR), &fclose);
    ScopedFile target(_tfopen(replacement.path, _T("wb")), &fclose);
    if (!source || !target) return false;
    const auto result = ste_opus::Rewrite(source.get(), target.get(), changes);
    if (result == ste_opus::Result::Unchanged) return true;
    if (result != ste_opus::Result::Written ||
        fflush(target.get()) != 0 || _commit(_fileno(target.get())) != 0)
        return false;
    if (fclose(target.release()) != 0) return false;

    // The existing Opus decoder independently checks the replacement headers
    // and stream length. No decoding or re-encoding is done.
    {
        auto original = OpenOpus(absolute);
        auto rewritten = OpenOpus(replacement.path);
        if (!original || !rewritten || op_link_count(original.get()) != 1 ||
            op_link_count(rewritten.get()) != 1 ||
            op_pcm_total(original.get(), -1) < 0 ||
            op_pcm_total(original.get(), -1) != op_pcm_total(rewritten.get(), -1))
            return false;
    }
    source.reset();

    TempFile backup;
    if (!backup.Create(directory)) return false;
    if (!DeleteFile(backup.path)) return false; // Reserve a unique backup name.
    if (ReplaceFile(absolute, replacement.path, backup.path, 0, nullptr, nullptr))
        return true; // TempFile removes the backup on success.

    // Replacement errors can leave the original at the backup path.
    // Recover it if possible; otherwise leave both files for manual recovery.
    if (GetFileAttributes(backup.path) != INVALID_FILE_ATTRIBUTES) {
        if (GetFileAttributes(absolute) == INVALID_FILE_ATTRIBUTES &&
            MoveFileEx(backup.path, absolute, MOVEFILE_WRITE_THROUGH))
            return false;
        backup.keep = true;
        replacement.keep = true;
        CString message;
        message.Format(_T("Opus save failed. Original backup:\r\n%s\r\nTemporary replacement:\r\n%s"),
            backup.path, replacement.path);
        MessageBox(NULL, message, _T("STEP_ogg"), MB_ICONERROR | MB_OK);
    }
    return false;
}

} // namespace

bool LoadFileOPUS(FILE_INFO *pFileMP3)
{
    auto file = OpenOpus(GetFullPath(pFileMP3));
    if (!file) return false;
    const OpusTags* tags = op_tags(file.get(), -1);
    if (!tags) return false;

    std::unique_ptr<OpusEditState> state(new OpusEditState());
    for (size_t i = 0; i < OpusFieldCount; ++i) {
        const auto& field = OpusFields[i];
        const char* value = opus_tags_query(tags, field.key, 0);
        if (!value && strcmp(field.key, "COMMENT") == 0)
            value = opus_tags_query(tags, "DESCRIPTION", 0);
        if (value) {
            std::unique_ptr<TCHAR, decltype(&free)> text(conv_utf8_to_tstr(value), &free);
            if (!text) return false;
            field.set(pFileMP3, text.get());
        } else {
            field.set(pFileMP3, _T(""));
        }
        state->saved[i] = field.get(pFileMP3);
    }

    const OpusHead* head = op_head(file.get(), -1);
    if (head) {
        TCHAR format[256];
        _sntprintf_s(format, _TRUNCATE, _T("OggOpus, %dkbps, %dHz(input), %dch"),
            op_bitrate(file.get(), -1) / 1000, head->input_sample_rate, head->channel_count);
        SetAudioFormat(pFileMP3, format);
    }
    const opus_int64 total = op_pcm_total(file.get(), -1);
    if (total >= 0) SetPlayTime(pFileMP3, static_cast<int>(total / 48000));
    SetFileSpecificInfo(pFileMP3, static_cast<CTag_Ogg*>(state.release()));
    return true;
}

bool WriteFileOPUS(FILE_INFO *pFileMP3)
{
    try {
        auto* state = static_cast<OpusEditState*>(
            static_cast<CTag_Ogg*>(GetFileSpecificInfo(pFileMP3)));
        if (!state) return false;
        CString desired[OpusFieldCount];
        std::vector<ste_opus::Update> changes;
        for (size_t i = 0; i < OpusFieldCount; ++i) {
            desired[i] = OpusFields[i].get(pFileMP3);
            if (desired[i] == state->saved[i]) continue;
            std::unique_ptr<char, decltype(&free)> utf8(conv_tstr_to_utf8(desired[i]), &free);
            if (!utf8) return false;
            changes.push_back({OpusFields[i].key, utf8.get()});
        }
        if (!SaveOpusTags(GetFullPath(pFileMP3), changes)) return false;
        for (size_t i = 0; i < OpusFieldCount; ++i) state->saved[i] = desired[i];
        return true;
    } catch (...) {
        return false;
    }
}
