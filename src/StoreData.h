#pragma once

#include "Packages.h"

#include <deque>
#include <map>

BString format_size(int64 bytes);
BString format_date(const char* isoDate);

enum app_state { kAvailable, kInstalled, kUpdatable };
enum job_kind { kNoJob, kWaiting, kDownloading, kInstalling, kRemoving, kFailed };

struct AppStatus {
	app_state state = kAvailable;
	BString installedVersion;
	BString launchPath;
	job_kind job = kNoJob;
	bool jobIsUpdate = false;
	bool canceling = false;
	int32 percent = 0;
};

// Only the window looper accesses this model. The package worker has its
// own snapshot. Each transaction rescans the system before the next starts.
class StoreModel {
public:
	const AppStatus& Status(const char* id) const;
	bool IsBusy(const char* id) const;
	bool CanRemove(const char* id) const;
	int32 CountUpdates() const;
	bool Scanned() const { return fScanned; }
	bool Checking() const { return fJob && fJob->operation == Operation::Refresh; }
	const char* ActiveId() const
	{
		return fJob && fJob->app >= 0 ? kCatalog[fJob->app].id.String() : nullptr;
	}
	bool Active() const { return fJob != nullptr; }
	bool Queue(const char* id, bool update);
	bool Start(Operation operation, BHandler* target, const char* id = nullptr);
	bool StartNext(BHandler* target);
	void Progress(int32 percent);
	bool Stop(const char* id);
	void CancelAll();
	std::unique_ptr<PackageJob> Finish();

private:
	bool fScanned = false;
	std::map<BString, AppStatus> fStatus;
	std::deque<BString> fQueue;
	std::unique_ptr<PackageJob> fJob;
};

StoreModel& the_store();
