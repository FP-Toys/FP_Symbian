/*
 * FP_Symbian (2026). GPL-2.0-only. javax.microedition.media.protocol.ContentDescriptor (JSR-135).
 */
package javax.microedition.media.protocol;

public class ContentDescriptor {

    private final String type;

    public ContentDescriptor(String contentType) {
        this.type = contentType;
    }

    public String getContentType() {
        return type;
    }
}
