#pragma once

#include "Catalog.h"
#include <Messenger.h>
#include <atomic>

constexpr uint32 kProgress = 'prgs', kDone = 'done';
enum class Operation { Refresh, Install, Remove };

struct InstalledApp {
	BString version;
	bool home = false;
	BString launchPath;
	bool OlderThan(const Listing& item) const;
};

// Owned by the window. Only the worker touches the snapshot until kDone.
struct PackageJob {
	Operation operation;
	int app;
	Catalog catalog;
	std::vector<InstalledApp> installed;
	BMessenger target;
	std::atomic<bool> cancel{false};
	BString notice;
	bool failed = false;
	bool refreshed = false;
	bool scanned = false;
	thread_id thread = -1;

	PackageJob(Operation op, int index, BHandler* handler);
	bool Start();
	void Join();
	void Progress(const BString& text, int percent);
private:
	static int32 Run(void* arg);
	void Execute();
	void Scan();
	void Change();
};
