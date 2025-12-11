/* fs.c: SimpleFS file system */

#include "sfs/fs.h"
#include "sfs/logging.h"
#include "sfs/utils.h"

#include <stdio.h>
#include <string.h>
#include <math.h>
/* External Functions */

/**
 * Debug FileSystem by doing the following:
 *
 *  1. Read SuperBlock and report its information.
 *
 *  2. Read Inode Table and report information about each Inode.
 *
 * @param       disk        Pointer to Disk structure.
 **/
void    fs_debug(Disk *disk) {
    Block block = {{0}};

    /* Read SuperBlock */
    if (disk_read(disk, 0, block.data) == DISK_FAILURE) {
        return;
    }

    printf("SuperBlock:\n");
    printf("    magic number is %s\n",
        (block.super.magic_number == MAGIC_NUMBER) ? "valid" : "invalid");
    printf("    %u blocks\n"         , block.super.blocks);
    printf("    %u inode blocks\n"   , block.super.inode_blocks);
    printf("    %u inodes\n"         , block.super.inodes);

    /* Read Inodes */
    Inode curr_inode;
    int inode_count = block.super.inode_blocks;
    int inode_idx = 0;
    for( int i = 1;  i < inode_count + 1; i++) {
        if (disk_read(disk, i, block.data) == DISK_FAILURE) {
            return;
        }

        for(int j = 0; j < INODES_PER_BLOCK; j++){
            curr_inode = block.inodes[j];

            if(curr_inode.valid) {
                
                printf("Inode %d:\n", inode_idx);
                printf("    size: %d bytes\n", curr_inode.size);
                printf("    direct blocks:");
                for(int k = 0; k < POINTERS_PER_INODE; k++) {
                    if(curr_inode.direct[k])
                    {printf(" %d", curr_inode.direct[k]);}
                }
                printf("\n");
                if(curr_inode.indirect) {
                    Block ind = {{0}};
                    if(disk_read(disk, curr_inode.indirect, ind.data) == DISK_FAILURE) {
                        return;
                    }
                    printf("    indirect block: %d", curr_inode.indirect
                    );
                    printf("\n");
                    printf("    indirect data blocks:");
                    for(int k = 0; k < POINTERS_PER_BLOCK; k++) {
                        if(ind.pointers[k]) {
                            printf(" %d" ,ind.pointers[k]);
                        }
                    }
                    printf("\n");
                }
                
            }
            inode_idx+=1;

        }
    }
    fflush(stdout);
}

/**
 * Format Disk by doing the following:
 *
 *  1. Write SuperBlock (with appropriate magic number, number of blocks,
 *  number of inode blocks, and number of inodes).
 *
 *  2. Clear all remaining blocks.
 *
 * Note: Do not format a mounted Disk!
 *
 * @param       fs      Pointer to FileSystem structure.
 * @param       disk    Pointer to Disk structure.
 * @return      Whether or not all disk operations were successful.
 **/
bool    fs_format(FileSystem *fs, Disk *disk) {
    if(!fs || !disk) {
        debug("FAILED DUE TO FS OR DISK");
        return false;
    }
    if(fs->disk) {
        return false;
    }

    fs->disk = disk;
    SuperBlock b = {0};
    b.magic_number = MAGIC_NUMBER;
    b.blocks = disk->blocks;
    b.inode_blocks = ceil((double)b.blocks * 0.1);
    b.inodes = INODES_PER_BLOCK * b.inode_blocks;

    char wipe[BLOCK_SIZE];
    memset(wipe, 0, BLOCK_SIZE);
    for(int i = 1; i < b.blocks; i ++) {
        if(disk_write(fs->disk, i, wipe) == DISK_FAILURE) {
            return false;
        }
    }
    
    return true;
}

/**
 * Mount specified FileSystem to given Disk by doing the following:
 *
 *  1. Read and check SuperBlock (verify attributes).
 *
 *  2. Verify and record FileSystem disk attribute.
 *
 *  3. Copy SuperBlock to FileSystem meta data attribute
 *
 *  4. Initialize FileSystem free blocks bitmap.
 *
 * Note: Do not mount a Disk that has already been mounted!
 *
 * @param       fs      Pointer to FileSystem structure.
 * @param       disk    Pointer to Disk structure.
 * @return      Whether or not the mount operation was successful.
 **/
bool    fs_mount(FileSystem *fs, Disk *disk) {
    Block block = {{0}};
    if(disk_read(disk, 0, block.data) == -1){
        return false;
    }
    // debug("Passed Read");
    // Verify sb
    if(block.super.magic_number != MAGIC_NUMBER) {
        return false;
    }
    // debug("Passed Magic Number");
    if(block.super.blocks != disk->blocks) {
        return false;
    }
    // debug("Passed Block Check");
    if(block.super.inode_blocks != ceil(0.1 * block.super.blocks)) {
        return false;
    }
    // debug("Passed Inode block");
    if(block.super.inodes != INODES_PER_BLOCK * block.super.inode_blocks) {
        return false;
    }
    // debug("Passed Inode Count");

    if(fs->disk) {
        return false;
    }
    // debug("Passed Prev. Mount");
    SuperBlock sb = {block.super.magic_number, block.super.blocks, block.super.inode_blocks, block.super.inodes};
    fs->disk = disk;
    fs->meta_data = sb;
    fs->free_blocks = (bool *)calloc(fs->meta_data.blocks, sizeof(bool));
    for(int i = 0; i < fs->meta_data.blocks; i ++) {
        fs->free_blocks[i] = true;
    }
    fs->free_blocks[0] = false;
    Block indir = {{0}};
    for(int i = 0; i < fs->meta_data.inode_blocks; i ++) {
        // debug("Marking %d as not free", i+1);
        fs->free_blocks[i+1] = false;
        if(disk_read(disk, i+1, block.data) != DISK_FAILURE) {
            for(int j = 0; j < INODES_PER_BLOCK; j++) {
                Inode node = block.inodes[j];
                if(node.valid) {
                    for(int k = 0; k < POINTERS_PER_INODE; k++) {
                        // debug("(dir) Marking %d as not free", node.direct[k]);
                        fs->free_blocks[node.direct[k]] = false;
                    }

                    if(node.indirect) {
                        // debug("ACTL indir block (%d) marked not free", node.indirect);
                        fs->free_blocks[node.indirect] = false;
                        if(disk_read(disk, node.indirect, indir.data) != -1) {
                            
                            for(int j = 0; j < POINTERS_PER_BLOCK; j++) {
                                uint32_t n = indir.pointers[j];
                                if (n != 0) {
                                    // debug("(indir) Marking %d as not free", n);
                                    fs->free_blocks[n] = false;

                                }
                            }
                        }
                    }
                }
            }
        }
    }

    return true;
}

/**
 * Unmount FileSystem from internal Disk by doing the following:
 *
 *  1. Set FileSystem disk attribute.
 *
 *  2. Release free blocks bitmap.
 *
 * @param       fs      Pointer to FileSystem structure.
 **/
void    fs_unmount(FileSystem *fs) {
    fs->disk = NULL;
    free(fs->free_blocks);
    fs->free_blocks = NULL;
}

/**
 * Allocate an Inode in the FileSystem Inode table by doing the following:
 *
 *  1. Search Inode table for free inode.
 *
 *  2. Reserve free inode in Inode table.
 *
 * Note: Be sure to record updates to Inode table to Disk.
 *
 * @param       fs      Pointer to FileSystem structure.
 * @return      Inode number of allocated Inode.
 **/
ssize_t fs_create(FileSystem *fs) {
    Block block = {{0}};
    for(int i = 0; i < fs->meta_data.inode_blocks; i++) {
        if(disk_read(fs->disk, 1 + i, block.data) != -1) {
            for(int j = 0; j < INODES_PER_BLOCK; j++) {
                if(!block.inodes[j].valid) {
                    block.inodes[j].valid = true;
                    block.inodes[j].size = 0;
                    disk_write(fs->disk, 1+i, block.data);
                    return INODES_PER_BLOCK * i + j;
                }
            }
        }
    }

    return -1;
}

bool load_inode(FileSystem *fs, size_t inode_number, Inode * node) {
    int inode_block = inode_number / INODES_PER_BLOCK + 1;
    int offset = inode_number % INODES_PER_BLOCK;
    Block block = {{0}};
    if(disk_read(fs->disk, inode_block, block.data) != DISK_FAILURE) {
        *node = block.inodes[offset];
        return true;
    }
    return false;        

}
bool save_inode(FileSystem *fs, size_t inode_number, Inode * node) {
    int inode_block = inode_number / INODES_PER_BLOCK + 1;
    int offset = inode_number % INODES_PER_BLOCK;
    Block block = {{0}};
    if(disk_read(fs->disk, inode_block, block.data) != DISK_FAILURE) {
        memcpy(&block.inodes[offset], node, sizeof(Inode));
        if(disk_write(fs->disk, inode_block, block.data)!= DISK_FAILURE) {
            return true;
        }
    }
    return false;
}


/**
 * Remove Inode and associated data from FileSystem by doing the following:
 *
 *  1. Load and check status of Inode.
 *
 *  2. Release any direct blocks.
 *
 *  3. Release any indirect blocks.
 *
 *  4. Mark Inode as free in Inode table.
 *
 * @param       fs              Pointer to FileSystem structure.
 * @param       inode_number    Inode to remove.
 * @return      Whether or not removing the specified Inode was successful.
 **/
bool    fs_remove(FileSystem *fs, size_t inode_number) {
    Block indir = {{0}};
    Inode *ci = malloc(sizeof(Inode));
    if(!load_inode(fs, inode_number, ci)){
        return false;
    }

    if(ci->valid) {
        debug("CI IS VALID");
        
        for(int i = 0; i < POINTERS_PER_INODE; i++) {
            debug("FREEING %d", ci->direct[i]);
            if(ci->direct[i] != 0){
            fs->free_blocks[ci->direct[i]] = true;}
        }
        if(ci->indirect) {
            
            if(disk_read(fs->disk, ci->indirect, indir.data) != -1) {
                
                for(int j = 0; j < POINTERS_PER_BLOCK; j++) {
                    uint32_t n = indir.pointers[j];
                    if (n != 0) {
                        fs->free_blocks[n] = true;

                    }
                }
            }
            fs->free_blocks[ci->indirect] = true;
        }
        ci->valid = false;
        ci->size = 0;
        if(save_inode(fs, inode_number, ci)){
            free(ci);
            return true;
        }
            
        }
    free(ci);
    return false;
}

/**
 * Return size of specified Inode.
 *
 * @param       fs              Pointer to FileSystem structure.
 * @param       inode_number    Inode to remove.
 * @return      Size of specified Inode (-1 if does not exist).
 **/
ssize_t fs_stat(FileSystem *fs, size_t inode_number) {
    Inode *ci = malloc(sizeof(Inode));

    if(!load_inode(fs, inode_number, ci) ) {
        free(ci);
        return -1;
    }
    if(ci->valid) {
        int size = ci->size;
        free(ci);
        return size;

    }

    free(ci);
    return -1;
}

/**
 * Read from the specified Inode into the data buffer exactly length bytes
 * beginning from the specified offset by doing the following:
 *
 *  1. Load Inode information.
 *
 *  2. Continuously read blocks and copy data to buffer.
 *
 *  Note: Data is read from direct blocks first, and then from indirect blocks.
 *
 * @param       fs              Pointer to FileSystem structure.
 * @param       inode_number    Inode to read data from.
 * @param       data            Buffer to copy data to.
 * @param       length          Number of bytes to read.
 * @param       offset          Byte offset from which to begin reading.
 * @return      Number of bytes read (-1 on error).
 **/
ssize_t fs_read(FileSystem *fs, size_t inode_number, char *data, size_t length, size_t offset) {
    Inode * node = malloc(sizeof(Inode));
    if(!load_inode(fs, inode_number, node)) {
        free(node);
        return -1;
    }
    int starting_block  = offset / BLOCK_SIZE;
    bool indir = false;
    if(starting_block > POINTERS_PER_INODE) {
        starting_block -= POINTERS_PER_INODE;
        indir = true;
    }
    int block_offset = offset % BLOCK_SIZE;
    length = min(length, node->size - offset);
    int bytes_read = 0;
    Block start = {{0}};
    if(offset >= node->size){
        free(node);
        return -1;
    }
    if(!indir) {
        // printf(
        //     "Node size: %d\n", node->size
        // );
        while((bytes_read < length && bytes_read < node->size) && starting_block < POINTERS_PER_INODE) {
            // printf("Remaining Bytes in Length: %d\n", length-bytes_read);
            if(node->direct[starting_block] == 0) {
                break;
            }
            if(disk_read(fs->disk, node->direct[starting_block], start.data) == DISK_FAILURE) {
                free(node);
                return -1;
            }
            
            if(length - bytes_read < BLOCK_SIZE) {
                // debug("Copying last %d bytes from block %d", length-bytes_read, node->direct[starting_block]);
                // debug("Bytes Read: %d, block_offset %d, copy length %d,", bytes_read, block_offset, length-bytes_read);
                memcpy(data+bytes_read, start.data+block_offset , length-bytes_read);
                bytes_read+=length-bytes_read;
                free(node);
                return bytes_read;
            }
            else {
                // debug("Copying %d bytes from block %d", BLOCK_SIZE, node->direct[starting_block]);
                memcpy(data+bytes_read, start.data+block_offset , BLOCK_SIZE);
                bytes_read += BLOCK_SIZE;
                block_offset= 0;
                starting_block +=1;
            }

        }

    }
    if(node->indirect) {
        if(!indir) {
            starting_block = 0;
        }
        Block indir_block = {{0}};
        if(disk_read(fs->disk, node->indirect, start.data) == DISK_FAILURE) {
            free(node);
            return -1;
        }
        for(int i = starting_block; i < POINTERS_PER_BLOCK; i++) {
            if(start.pointers[i]) {
                if(disk_read(fs->disk, start.pointers[i], indir_block.data) == DISK_FAILURE) {
                    free(node);
                    return -1;
                }
                if(length - bytes_read < BLOCK_SIZE) {
                    // debug("Copying last %d bytes from block %d", length-bytes_read, node->direct[starting_block]);
                    memcpy(data+bytes_read, indir_block.data+block_offset , length-bytes_read);
                    bytes_read+=length-bytes_read;
                    free(node);
                    return bytes_read;
                }
                else {
                    // debug("Copying %d bytes from block %d", BLOCK_SIZE, node->direct[starting_block]);
                    memcpy(data+bytes_read, indir_block.data+block_offset, BLOCK_SIZE);
                    bytes_read += BLOCK_SIZE;
                    block_offset= 0;
                    starting_block +=1;
                }

            }
        }



    }
    free(node);
    return bytes_read;
}

/**
 * Write to the specified Inode from the data buffer exactly length bytes
 * beginning from the specified offset by doing the following:
 *
 *  1. Load Inode information.
 *
 *  2. Continuously copy data from buffer to blocks.
 *
 *  Note: Data is read from direct blocks first, and then from indirect blocks.
 *
 * @param       fs              Pointer to FileSystem structure.
 * @param       inode_number    Inode to write data to.
 * @param       data            Buffer with data to copy
 * @param       length          Number of bytes to write.
 * @param       offset          Byte offset from which to begin writing.
 * @return      Number of bytes read (-1 on error).
 **/
ssize_t fs_write(FileSystem *fs, size_t inode_number, char *data, size_t length, size_t offset) {
    Inode *node = malloc(sizeof(Inode));

    if (!load_inode(fs, inode_number, node)) {
        free(node);
        return -1;
    }
    int starting_block  = offset / BLOCK_SIZE;
    bool indir = false;
    if(starting_block >= POINTERS_PER_INODE) {
        starting_block -= POINTERS_PER_INODE;
        indir = true;
    }
    int block_offset = offset % BLOCK_SIZE;
    int bytes_to_write = 0;
    int bytes_written = 0;
    Block start = {{0}};
    if(!indir) {
        
        while(bytes_written < length && starting_block < POINTERS_PER_INODE) {
            if(!node->direct[starting_block]) {
                for(int i = fs->meta_data.inode_blocks+1; i < fs->meta_data.blocks; i ++) {
                   if(fs->free_blocks[i]){
                    // printf("Block FOund: %d\n",i);
                    node->direct[starting_block] = i;
                    fs->free_blocks[i] = false;

                    break;
                   }
                }
            }
            bytes_to_write = min(length-bytes_written, BLOCK_SIZE);
            if(node->direct[starting_block] && disk_write(fs->disk, node->direct[starting_block], data+bytes_written+block_offset) == DISK_FAILURE) {
                free(node);
                // debug("Couldn't write to block %d", node->direct[starting_block]);
                return -1;
            }

            
            // printf("Wrote %d blocks to Block %d\n", bytes_written, node->direct[starting_block]);
            block_offset = 0;
            bytes_written+=bytes_to_write;
            starting_block+=1;
        }
    }
    //indirect parsin
    if(!node->indirect && bytes_written < length) {
        debug("starting indirect init");
        int new_block = 0;
        for(int i = fs->meta_data.inode_blocks+1; i < fs->meta_data.blocks; i++) {
            if(fs->free_blocks[i]) {
                new_block = i;
                fs->free_blocks[i] = false;
                
                
                break;
            }
        }
        if (new_block == 0) {
        debug("Disk full! Cannot allocate indirect block.");
        }
        else {
            Block zero = {{0}};
            disk_write(fs->disk, new_block, zero.data);
            node->indirect = new_block;
        }

        // 3. Assign only if successful
        
    }
    if(node->indirect){
        if(!indir) {starting_block = 0;}
        int indir_block_idx = starting_block;
        if(disk_read(fs->disk, node->indirect, start.data) == DISK_FAILURE) {
            debug("couldn't read indir block");
            free(node);
            return -1;
        }
        while(bytes_written < length && indir_block_idx < POINTERS_PER_BLOCK) {
            if(start.pointers[indir_block_idx] == 0) {
                for(int i = fs->meta_data.inode_blocks+1; i < fs->meta_data.blocks; i ++) {
                   if(fs->free_blocks[i]){
                    // printf("Block FOund: %d\n",i);
                    start.pointers[indir_block_idx] = i;
                    fs->free_blocks[i] = false;
                    disk_write(fs->disk, node->indirect, start.data);
                    break;
                   }
                }
                
            }
            bytes_to_write = min(length-bytes_written, BLOCK_SIZE);
            if(disk_write(fs->disk, start.pointers[indir_block_idx], data+bytes_written) == DISK_FAILURE) {
                free(node);
                // debug("(indir) Couldn't write to block %d", node->direct[indir_block_idx]);
                return -1;
            }
            bytes_written += bytes_to_write;
            indir_block_idx ++;

            


        }

    }
    else {
        debug("SKIPEED INDIR BLOCK");
    }
    node->size = max(node->size, offset + length);
    save_inode(fs, inode_number, node);
    free(node);
    return bytes_written;
}

/* vim: set expandtab sts=4 sw=4 ts=8 ft=c: */

