#include "ui/Clipboard.hpp"

#import <AppKit/AppKit.h>

namespace xpt::ui {
bool copyText(std::string_view text) {
  @autoreleasepool {
    NSString* value = [[NSString alloc] initWithBytes:text.data() length:text.size() encoding:NSUTF8StringEncoding];
    if (!value) return false;
    NSPasteboard* clipboard = [NSPasteboard generalPasteboard];
    [clipboard clearContents];
    return [clipboard setString:value forType:NSPasteboardTypeString];
  }
}

std::optional<std::string> pasteText(std::size_t maxBytes) {
  @autoreleasepool {
    NSString* value = [[NSPasteboard generalPasteboard] stringForType:NSPasteboardTypeString];
    if (!value || [value length] > maxBytes) return std::nullopt;
    NSData* bytes = [value dataUsingEncoding:NSASCIIStringEncoding];
    if (!bytes || [bytes length] == 0 || [bytes length] > maxBytes) return std::nullopt;
    return std::string(static_cast<const char*>([bytes bytes]), [bytes length]);
  }
}
}
