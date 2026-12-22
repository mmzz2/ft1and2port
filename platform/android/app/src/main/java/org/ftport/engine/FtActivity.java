// SDLActivity + 공개판 가져오기 도우미 (docs/PUBLIC_DIST_PLAN.md 3.2).
//
// 가져오기 화면은 네이티브(engine/game/import_screen, platform/desktop/android_import.h)가 그린다.
// 네이티브가 SDL 스레드에서 아래 정적 메서드를 JNI로 부른다:
//   startPick(folder), pickDone(), pickResult()
//                   SAF로 폴더(ACTION_OPEN_DOCUMENT_TREE) 또는 파일(ACTION_OPEN_DOCUMENT) 고르기
//   listTree(uri)   고른 폴더 안의 파일 목록 "크기\t문서 URI\t상대 경로" (하위 폴더까지)
//   fileInfo(uri)   고른 파일의 "크기\t이름"
//   openFd(uri)     읽기 전용 fd (네이티브가 pread로 읽고 닫는다)
package org.ftport.engine;

import android.content.ContentResolver;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;

import org.libsdl.app.SDLActivity;

import java.util.ArrayList;

public class FtActivity extends SDLActivity {
    private static final int REQ_TREE = 0x4654;
    private static final int REQ_FILE = 0x4655;
    private static final Object sLock = new Object();
    private static boolean sWaiting;
    private static String sResult;

    private static void done(String uri) {
        synchronized (sLock) {
            sResult = uri;
            sWaiting = false;
            sLock.notifyAll();
        }
    }

    // 고르기 창을 띄우고 바로 돌아간다 (SDL 스레드). 기다리는 동안 네이티브는 SDL 이벤트를 계속 처리해야
    // 앱이 일시정지·재개될 때 화면(EGL)이 되살아난다. 끝났는지는 pickDone, 결과는 pickResult
    public static void startPick(final boolean folder) {
        final SDLActivity a = mSingleton;
        synchronized (sLock) {
            sWaiting = true;
            sResult = null;
        }
        if (a == null) {
            done(null);
            return;
        }
        a.runOnUiThread(() -> {
            Intent i;
            if (folder) {
                i = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
            } else {
                i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                i.addCategory(Intent.CATEGORY_OPENABLE);
                i.setType("*/*");
            }
            try {
                a.startActivityForResult(i, folder ? REQ_TREE : REQ_FILE);
            } catch (Exception e) {
                done(null);
            }
        });
    }

    public static boolean pickDone() {
        synchronized (sLock) {
            return !sWaiting;
        }
    }

    // 고른 URI. 취소하면 null
    public static String pickResult() {
        synchronized (sLock) {
            return sResult;
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        if (requestCode == REQ_TREE || requestCode == REQ_FILE) {
            Uri u = (resultCode == RESULT_OK && data != null) ? data.getData() : null;
            done(u != null ? u.toString() : null);
            return;
        }
        super.onActivityResult(requestCode, resultCode, data);
    }

    public static String[] listTree(String tree) {
        ArrayList<String> out = new ArrayList<>();
        try {
            Uri t = Uri.parse(tree);
            walk(mSingleton.getContentResolver(), t, DocumentsContract.getTreeDocumentId(t), "", 0, out);
        } catch (Exception e) {
            // 읽은 데까지
        }
        return out.toArray(new String[0]);
    }

    private static void walk(ContentResolver cr, Uri tree, String doc, String rel, int depth, ArrayList<String> out) {
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, doc);
        String[] cols = {DocumentsContract.Document.COLUMN_DOCUMENT_ID, DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                DocumentsContract.Document.COLUMN_MIME_TYPE, DocumentsContract.Document.COLUMN_SIZE};
        ArrayList<String[]> dirs = new ArrayList<>();
        try (Cursor c = cr.query(children, cols, null, null, null)) {
            if (c == null) return;
            while (c.moveToNext()) {
                String id = c.getString(0), name = c.getString(1), mime = c.getString(2);
                if (name == null || id == null) continue;
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(mime)) {
                    dirs.add(new String[] {id, name});
                } else {
                    long size = c.isNull(3) ? 0 : c.getLong(3);
                    out.add(size + "\t" + DocumentsContract.buildDocumentUriUsingTree(tree, id) + "\t" + rel + name);
                }
            }
        }
        if (depth < 8)
            for (String[] d : dirs) walk(cr, tree, d[0], rel + d[1] + "/", depth + 1, out);
    }

    public static String fileInfo(String uri) {
        try (Cursor c = mSingleton.getContentResolver().query(Uri.parse(uri),
                new String[] {OpenableColumns.SIZE, OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (c != null && c.moveToFirst()) return (c.isNull(0) ? 0 : c.getLong(0)) + "\t" + c.getString(1);
        } catch (Exception e) {
            // 아래
        }
        return null;
    }

    public static int openFd(String uri) {
        try {
            ParcelFileDescriptor p = mSingleton.getContentResolver().openFileDescriptor(Uri.parse(uri), "r");
            return p == null ? -1 : p.detachFd();
        } catch (Exception e) {
            return -1;
        }
    }
}
