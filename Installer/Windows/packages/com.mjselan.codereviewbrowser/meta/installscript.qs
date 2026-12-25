// Component script for com.mjselan.codereviewbrowser.
// Adds Start Menu shortcuts on install; IFW removes them again on uninstall
// because CreateShortcut operations are transactional.

function Component()
{
}

Component.prototype.createOperations = function()
{
    // Default operations: extract files, write maintenance tool, etc.
    component.createOperations();

    if (systemInfo.productType === "windows") {
        var appExe = "@TargetDir@/codereviewbrowser.exe";

        // Application shortcut in Start Menu
        component.addOperation("CreateShortcut",
            appExe,
            "@StartMenuDir@/CodeReviewBrowser.lnk",
            "iconPath=" + appExe,
            "iconId=0",
            "workingDirectory=@TargetDir@");

        // Maintenance tool shortcut
        var maint = "@TargetDir@/maintenancetool.exe";
        component.addOperation("CreateShortcut",
            maint,
            "@StartMenuDir@/Uninstall CodeReviewBrowser.lnk",
            "iconPath=" + maint,
            "iconId=0",
            "workingDirectory=@TargetDir@");

        // -------------------------------------------------------------
        // Register file associations for "Open with..."
        // -------------------------------------------------------------
        // CodeReviewBrowser is a project/folder browser with a plain-text
        // editor; it makes no Markdown document claims. Register plain text
        // files only, under a shared ProgId.
        // Command format: "path/to/codereviewbrowser.exe" "%1"
        var command = "\"" + appExe + "\" \"%1\"";

        component.addOperation("RegisterFileType",
            "txt",                                    // extension (without dot)
            command,                                  // launch command
            "Text File",                              // description
            "text/plain",                             // MIME / content type
            appExe + ",0",                            // icon (icon 0 from your exe)
            "ProgId=com.mjselan.codereviewbrowser.txt"  // explicit ProgId
        );
    }
}
