// dd_mount.cpp -- see dd_mount.h. If a partition doesn't exist, its letter leads
// nowhere, and the browser and FTP leave it out.
#include <xtl.h>
#include "xboxinternals.h"
#include "dd_mount.h"

struct DriveMap { char letter; const char* device; };
static const DriveMap k_drives[] = {
    { 'C', "\\Device\\Harddisk0\\Partition2" },
    { 'E', "\\Device\\Harddisk0\\Partition1" },
    { 'F', "\\Device\\Harddisk0\\Partition6" },
    { 'G', "\\Device\\Harddisk0\\Partition7" },
    { 'X', "\\Device\\Harddisk0\\Partition3" },
    { 'Y', "\\Device\\Harddisk0\\Partition4" },
    { 'Z', "\\Device\\Harddisk0\\Partition5" }
};

void Mount_HddPartitions(void)
{
    char linkBuf[8];
    STRING link, dev;
    int i, n;
    for (i = 0; i < (int)(sizeof(k_drives) / sizeof(k_drives[0])); ++i) {
        linkBuf[0] = '\\'; linkBuf[1] = '?'; linkBuf[2] = '?'; linkBuf[3] = '\\';
        linkBuf[4] = k_drives[i].letter; linkBuf[5] = ':'; linkBuf[6] = 0;
        for (n = 0; k_drives[i].device[n]; ++n) {}
        link.Length = 6; link.MaximumLength = 7; link.Buffer = linkBuf;
        dev.Length = (USHORT)n; dev.MaximumLength = (USHORT)(n + 1);
        dev.Buffer = (char*)k_drives[i].device;
        IoCreateSymbolicLink(&link, &dev);      // fails harmlessly if it already exists
    }
}
