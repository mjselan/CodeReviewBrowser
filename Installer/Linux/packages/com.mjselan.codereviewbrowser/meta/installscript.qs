// Component script for the Linux com.mjselan.codereviewbrowser package.
// The payload is extracted by IFW's default operations; this script ensures
// the binary is executable and registers a desktop entry so the app shows
// up in GNOME/KDE launchers. All operations are transactional, so uninstall
// removes the desktop entry together with the files.

function Component()
{
}

Component.prototype.createOperations = function()
{
    // Default operations: extract files, write maintenance tool, etc.
    component.createOperations();

    // Note: systemInfo.productType is the distro ID here (QSysInfo favors
    // "ubuntu", "debian", ... on Linux), so discriminate on the kernel.
    if (systemInfo.kernelType === "linux") {
        // The execute bit can be lost when the package archive is created
        // on some systems; make the launch deterministic. The wrapper and
        // the real binary are both covered.
        component.addOperation("Execute",
            "chmod", "+x", "@TargetDir@/codereviewbrowser",
            "@TargetDir@/codereviewbrowser.bin");

        // Launcher entry in the user's applications directory. Icon points
        // at the staged PNG inside the install dir, so no hicolor install
        // or gtk-update-icon-cache step is needed.
        component.addOperation("CreateDesktopEntry",
            "@HomeDir@/.local/share/applications/codereviewbrowser.desktop",
            "Type=Application\n" +
            "Name=CodeReviewBrowser\n" +
            "GenericName=Code Review Browser\n" +
            "Comment=Browse project files and export codetree.txt context bundles\n" +
            "Exec=@TargetDir@/codereviewbrowser %F\n" +
            "Icon=@TargetDir@/codereviewbrowser.png\n" +
            "Terminal=false\n" +
            "Categories=Development;Utility;\n" +
            "MimeType=inode/directory;text/plain;\n" +
            "StartupWMClass=codereviewbrowser\n" +
            "Keywords=code;review;browser;project;export;\n");
    }
}
