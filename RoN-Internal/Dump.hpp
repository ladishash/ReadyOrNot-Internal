#pragma once

// Writes everything the tool can see to the console and log (F9)
namespace Dump
{
    // Any thread: asks for a dump on the next frame
    void Request();

    // Game thread only, because it calls game functions
    void RunIfRequested();
}
